#include "Scanner.h"
#include <utility>

namespace dko
{
ScanEngine::ScanEngine()
{
    formats.registerBasicFormats();
}

void ScanEngine::setCache (const std::vector<SoundInfo>& sounds)
{
    cache.clear();
    for (auto& s : sounds)
        cache[s.path] = s;
}

std::vector<SoundInfo> ScanEngine::getCache() const
{
    std::vector<SoundInfo> list;
    list.reserve (cache.size());
    for (auto& [path, s] : cache)
        list.push_back (s);
    return list;
}

bool ScanEngine::isInside (const juce::String& path, const juce::StringArray& folders)
{
    const juce::File file (path);

    for (auto& f : folders)
        if (file.isAChildOf (juce::File (f)))
            return true;

    return false;
}

std::vector<ScanEngine::Entry> ScanEngine::listFiles (const juce::StringArray& folders, juce::StringArray& missing,
                                                      const std::function<bool()>& shouldStop)
{
    std::vector<Entry> entries;
    std::set<juce::String> seen;

    for (auto& folder : folders)
    {
        const juce::File dir (folder);

        if (! dir.isDirectory())
        {
            missing.add (folder);
            continue;
        }

        for (const auto& item : juce::RangedDirectoryIterator (dir, true, "*", juce::File::findFiles))
        {
            if (shouldStop != nullptr && shouldStop())
                break;

            const auto file = item.getFile();

            if (item.isHidden() || ! Fingerprint::isAudioFile (file))
                continue;

            if (seen.insert (file.getFullPathName()).second)
                entries.push_back ({ file, item.getFileSize(), item.getModificationTime().toMilliseconds() });
        }
    }

    return entries;
}

std::shared_ptr<ScanResults> ScanEngine::scan (const juce::StringArray& folders, float threshold,
                                               const std::function<bool()>& shouldStop, Progress* progress)
{
    auto results = std::make_shared<ScanResults>();

    if (progress != nullptr)
    {
        progress->phase = 1;
        progress->done = 0;
        progress->total = 0;
    }

    const auto entries = listFiles (folders, results->missingFolders, shouldStop);
    std::set<juce::String> present;

    if (progress != nullptr)
    {
        progress->phase = 2;
        progress->total = (int) entries.size();
    }

    for (auto& e : entries)
    {
        if (shouldStop != nullptr && shouldStop())
            return nullptr;

        const auto path = e.file.getFullPathName();
        present.insert (path);

        auto it = cache.find (path);
        const auto known = it != cache.end();

        if (! known || it->second.fileSize != e.size || it->second.modTime != e.modTime)
        {
            SoundInfo info;
            Fingerprint::analyseFile (formats, e.file, info);
            info.fileSize = e.size;
            info.modTime = e.modTime;
            cache[path] = std::move (info);
            ++(known ? results->updated : results->added);
        }

        if (progress != nullptr)
            ++progress->done;
    }

    // Fichiers disparus : retirés du cache, sauf ceux d'un dossier introuvable (disque débranché).
    for (auto it = cache.begin(); it != cache.end();)
    {
        const auto inMissing = isInside (it->first, results->missingFolders);
        const auto followed = isInside (it->first, folders);

        if (! followed || (! inMissing && present.count (it->first) == 0))
        {
            if (followed)
                ++results->removed;
            it = cache.erase (it);
        }
        else
        {
            ++it;
        }
    }

    for (auto& path : present)
    {
        const auto& s = cache.at (path);
        results->sounds.push_back (s);
        if (! s.readable)
            ++results->unreadable;
    }

    if (progress != nullptr)
        progress->phase = 3;

    results->groups = DuplicateFinder::findGroups (results->sounds, threshold, shouldStop);
    results->finishedAt = juce::Time::currentTimeMillis();

    if (progress != nullptr)
        progress->phase = 0;

    return (shouldStop != nullptr && shouldStop()) ? nullptr : results;
}

std::shared_ptr<ScanResults> ScanEngine::fromCache (const juce::StringArray& folders, float threshold,
                                                    const std::function<bool()>& shouldStop)
{
    auto results = std::make_shared<ScanResults>();
    results->fromCache = true;

    for (auto& folder : folders)
        if (! juce::File (folder).isDirectory())
            results->missingFolders.add (folder);

    for (auto& [path, s] : cache)
        if (isInside (path, folders) && ! isInside (path, results->missingFolders))
        {
            results->sounds.push_back (s);
            if (! s.readable)
                ++results->unreadable;
        }

    results->groups = DuplicateFinder::findGroups (results->sounds, threshold, shouldStop);
    results->finishedAt = juce::Time::currentTimeMillis();
    return results;
}

ChangeReport ScanEngine::checkChanges (const juce::StringArray& folders, const std::function<bool()>& shouldStop) const
{
    ChangeReport report;
    const auto entries = listFiles (folders, report.missingFolders, shouldStop);
    std::set<juce::String> present;

    const auto mark = [&] (const juce::String& path)
    {
        for (auto& f : folders)
            if (juce::File (path).isAChildOf (juce::File (f)))
                report.changedFolders.addIfNotAlreadyThere (f);
    };

    for (auto& e : entries)
    {
        const auto path = e.file.getFullPathName();
        present.insert (path);

        auto it = cache.find (path);
        if (it == cache.end())
        {
            ++report.added;
            mark (path);
        }
        else if (it->second.fileSize != e.size || it->second.modTime != e.modTime)
        {
            ++report.modified;
            mark (path);
        }
    }

    for (auto& [path, s] : cache)
        if (isInside (path, folders) && ! isInside (path, report.missingFolders) && present.count (path) == 0)
        {
            ++report.removed;
            mark (path);
        }

    return report;
}

//==============================================================================
Scanner::Scanner (juce::File folder)
    : juce::Thread ("Drumkit Organizer scan"), dataFolder (std::move (folder))
{
    startThread (juce::Thread::Priority::low);
}

Scanner::~Scanner()
{
    alive->store (false);
    signalThreadShouldExit();
    wake.signal();
    stopThread (10000);
}

void Scanner::start (Job job, const juce::StringArray& folders, float threshold)
{
    {
        const juce::ScopedLock sl (lock);
        // Une demande de scan complet n'est jamais remplacée par une demande plus légère.
        if (! (pendingJob == Job::fullScan && job != Job::fullScan))
            pendingJob = job;
        pendingFolders = folders;
        pendingThreshold = threshold;
    }

    busy = true;
    wake.signal();
}

void Scanner::run()
{
    while (! threadShouldExit())
    {
        Job job;
        juce::StringArray folders;
        float threshold;

        {
            const juce::ScopedLock sl (lock);
            job = std::exchange (pendingJob, Job::none);
            folders = pendingFolders;
            threshold = pendingThreshold;
        }

        if (job == Job::none)
        {
            busy = false;
            wake.wait (-1);
            continue;
        }

        busy = true;
        runJob (job, folders, threshold);
    }
}

void Scanner::runJob (Job job, const juce::StringArray& folders, float threshold)
{
    const auto stop = [this] { return threadShouldExit(); };

    const auto deliver = [this] (auto callbackMember, auto value)
    {
        juce::MessageManager::callAsync ([this, flag = alive, callbackMember, value]
        {
            if (flag->load() && this->*callbackMember != nullptr)
                (this->*callbackMember) (value);
        });
    };

    if (! cacheLoaded)
    {
        engine.setCache (Library::loadCache (dataFolder));
        cacheLoaded = true;
    }

    if (job == Job::open || job == Job::regroup)
    {
        // Affiche tout de suite les résultats du dernier scan…
        if (auto r = engine.fromCache (folders, threshold, stop))
            deliver (&Scanner::onResults, std::shared_ptr<const ScanResults> (r));

        // … puis regarde, sans rien analyser, si les dossiers ont changé depuis.
        if (job == Job::open && ! threadShouldExit())
            deliver (&Scanner::onChanges, engine.checkChanges (folders, stop));

        return;
    }

    if (job == Job::fullScan)
        engine.clearCache();

    if (auto r = engine.scan (folders, threshold, stop, &progress))
    {
        Library::saveCache (dataFolder, engine.getCache());
        deliver (&Scanner::onResults, std::shared_ptr<const ScanResults> (r));
        ChangeReport none;
        none.missingFolders = r->missingFolders;
        deliver (&Scanner::onChanges, none);
    }

    progress.phase = 0;
}
} // namespace dko
