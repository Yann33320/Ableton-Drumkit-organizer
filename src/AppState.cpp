#include "AppState.h"

using namespace dko;

AppState::AppState (PreviewPlayer& p)
    : player (p),
      dataFolder (Library::defaultDataFolder()),
      settings (Library::loadSettings (dataFolder)),
      scanner (dataFolder)
{
    formats.registerBasicFormats();

    scanner.onResults = [this] (std::shared_ptr<const ScanResults> r)
    {
        results = std::move (r);

        if (! results->fromCache)
        {
            settings.lastScan = results->finishedAt;
            saveSettings();
        }

        sendChangeMessage();
    };

    scanner.onChanges = [this] (const ChangeReport& c)
    {
        changes = c;
        sendChangeMessage();
    };
}

AppState::~AppState()
{
    alive->store (false);
    player.stop();
    clipLoader.removeAllJobs (true, 5000);
}

void AppState::windowOpened()
{
    if (! scanner.isBusy())
        startJob (Scanner::Job::open);
}

void AppState::startJob (Scanner::Job job)
{
    scanner.start (job, settings.folders, settings.threshold);
    sendChangeMessage();
}

void AppState::saveSettings()
{
    Library::saveSettings (dataFolder, settings);
}

void AppState::addFolder (const juce::File& folder)
{
    if (! folder.isDirectory())
        return;

    const auto path = folder.getFullPathName();

    // Un dossier déjà inclus dans un dossier suivi n'apporte rien ; un dossier parent remplace ses enfants.
    for (auto& f : settings.folders)
        if (path == f || folder.isAChildOf (juce::File (f)))
            return;

    for (int i = settings.folders.size(); --i >= 0;)
        if (juce::File (settings.folders[i]).isAChildOf (folder))
            settings.folders.remove (i);

    settings.folders.add (path);
    saveSettings();
    startJob (Scanner::Job::refresh);   // premier scan aussitôt, comme prévu dans la structure
}

void AppState::removeFolder (const juce::String& path)
{
    settings.folders.removeString (path);
    saveSettings();
    startJob (Scanner::Job::regroup);
}

void AppState::refresh()     { startJob (Scanner::Job::refresh); }
void AppState::fullScan()    { startJob (Scanner::Job::fullScan); }

void AppState::setThreshold (float t)
{
    settings.threshold = juce::jlimit (70.0f, 100.0f, t);
    saveSettings();
    startJob (Scanner::Job::regroup);
}

void AppState::setReduceAnimations (bool r)
{
    settings.reduceAnimations = r;
    saveSettings();
    sendChangeMessage();
}

AppState::Status AppState::statusOf (const DuplicateGroup& g) const
{
    auto it = settings.decisions.find (g.key);
    if (it == settings.decisions.end())
        return Status::toCheck;

    return it->second == "both" ? Status::keepAll : Status::keepOne;
}

juce::String AppState::keptPath (const DuplicateGroup& g) const
{
    auto it = settings.decisions.find (g.key);
    if (it != settings.decisions.end() && it->second.startsWith ("keep:"))
        return it->second.fromFirstOccurrenceOf ("keep:", false, false);

    if (results != nullptr && ! g.members.empty())
        return results->sounds[(size_t) g.members.front()].path;

    return {};
}

void AppState::keep (const DuplicateGroup& g, const juce::String& path)
{
    settings.decisions[g.key] = "keep:" + path;
    saveSettings();
    sendChangeMessage();
}

void AppState::keepAll (const DuplicateGroup& g)
{
    settings.decisions[g.key] = "both";
    saveSettings();
    sendChangeMessage();
}

void AppState::resetDecision (const DuplicateGroup& g)
{
    settings.decisions.erase (g.key);
    saveSettings();
    sendChangeMessage();
}

int AppState::countToCheck() const
{
    if (results == nullptr)
        return 0;

    int n = 0;
    for (auto& g : results->groups)
        if (statusOf (g) == Status::toCheck)
            ++n;
    return n;
}

void AppState::loadClip (const juce::String& path, ClipCallback callback)
{
    if (auto it = clips.find (path); it != clips.end())
    {
        callback (it->second);
        return;
    }

    clipLoader.addJob ([this, path, callback, flag = alive]
    {
        auto clip = std::make_shared<AudioClip>();
        clip->path = path;

        if (std::unique_ptr<juce::AudioFormatReader> reader { formats.createReaderFor (juce::File (path)) };
            reader != nullptr && reader->sampleRate > 0 && reader->numChannels > 0)
        {
            const auto length = (int) juce::jmin (reader->lengthInSamples, (juce::int64) (60.0 * reader->sampleRate));
            const auto channels = (int) juce::jmin (2u, reader->numChannels);
            clip->rate = reader->sampleRate;
            clip->audio.setSize (channels, juce::jmax (1, length));
            clip->audio.clear();
            clip->ok = length > 0 && reader->read (&clip->audio, 0, length, 0, true, channels > 1);
            clip->duration = length / clip->rate;

            // Forme d'onde : min et max du son mono par tranche de 2,5 ms.
            const auto perPeak = juce::jmax (1, (int) (clip->rate / AudioClip::peaksPerSecond));
            float loudest = 0.0f;
            int onsetSample = -1;

            for (int start = 0; start < length; start += perPeak)
            {
                float lo = 0.0f, hi = 0.0f;
                for (int i = start; i < juce::jmin (length, start + perPeak); ++i)
                {
                    float v = 0.0f;
                    for (int ch = 0; ch < channels; ++ch)
                        v += clip->audio.getSample (ch, i);
                    v /= (float) channels;
                    lo = juce::jmin (lo, v);
                    hi = juce::jmax (hi, v);
                }

                clip->peaks.push_back (lo);
                clip->peaks.push_back (hi);
                loudest = juce::jmax (loudest, hi, -lo);
            }

            for (size_t i = 0; i < clip->peaks.size() / 2 && onsetSample < 0; ++i)
                if (juce::jmax (clip->peaks[i * 2 + 1], -clip->peaks[i * 2]) > loudest * 0.00316f)
                    onsetSample = (int) i * perPeak;

            clip->onset = juce::jmax (0, onsetSample) / clip->rate;
        }

        juce::MessageManager::callAsync ([this, clip, callback, flag]
        {
            if (! flag->load())
                return;

            if (clips.size() > 48)
                clips.clear();

            clips[clip->path] = clip;
            callback (clip);
        });
    });
}

void AppState::play (const std::shared_ptr<const AudioClip>& clip, double startSeconds, int id)
{
    if (clip != nullptr && clip->ok)
        player.play (clip->audio, clip->rate, startSeconds, id);
}

void AppState::stop()
{
    player.stop();
}
