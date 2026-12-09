#include "AppState.h"

using namespace dko;

AppState::AppState (PreviewPlayer& p)
    : player (p),
      dataFolder (Library::defaultDataFolder()),
      settings (Library::loadSettings (dataFolder)),
      scanner (dataFolder)
{
    formats.registerBasicFormats();
    Category::setCustomisation (settings.categoryNames, settings.categoryColours);
    classifier.loadFrom (dataFolder);
    journal = LibraryBuilder::loadJournal (dataFolder);

    scanner.onResults = [this] (std::shared_ptr<const ScanResults> r)
    {
        results = std::move (r);
        updateSort();

        // Mêmes sons qu'avant (seuil changé, réouverture) : la carte reste valable.
        if (map != nullptr && map->source != results && map->source->sounds.size() == results->sounds.size())
        {
            bool same = true;
            for (size_t i = 0; i < results->sounds.size() && same; ++i)
                same = results->sounds[i].path == map->source->sounds[i].path
                    && results->sounds[i].modTime == map->source->sounds[i].modTime
                    && results->sounds[i].fileSize == map->source->sounds[i].fileSize;

            if (same)
            {
                auto copy = std::make_shared<MapData> (*map);
                copy->source = results;
                map = copy;
            }
        }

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
    buildStop.store (true);
    mapStop.store (true);
    builder.removeAllJobs (true, 10000);
    mapper.removeAllJobs (true, 10000);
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

void AppState::setUiSounds (bool on)
{
    settings.uiSounds = on;
    saveSettings();
    sendChangeMessage();
}

void AppState::setFavourite (const juce::String& path, bool on)
{
    if (on) settings.favourites.addIfNotAlreadyThere (path);
    else    settings.favourites.removeString (path);
    saveSettings();
    sendChangeMessage();
}

void AppState::setShortlisted (const juce::String& path, bool on)
{
    if (on) settings.shortlist.addIfNotAlreadyThere (path);
    else    settings.shortlist.removeString (path);
    saveSettings();
    sendChangeMessage();
}

void AppState::clearShortlist()
{
    settings.shortlist.clear();
    saveSettings();
    sendChangeMessage();
}

void AppState::setDefaultZoom (float z)
{
    settings.defaultZoom = z;
    saveSettings();
}

void AppState::setCategoryName (int category, const juce::String& name)
{
    if (! juce::isPositiveAndBelow (category, (int) Category::count))
        return;
    while (settings.categoryNames.size() < Category::count)
        settings.categoryNames.add ({});
    settings.categoryNames.set (category, name.trim().replace (":", " ").replace ("/", "-"));
    Category::setCustomisation (settings.categoryNames, settings.categoryColours);
    saveSettings();
    classifier.loadFrom (dataFolder);       // un mot-clé « NouveauNom: … » peut désormais compter
    updateSort();
    sendChangeMessage();
}

void AppState::setCategoryColour (int category, juce::uint32 argb)
{
    if (! juce::isPositiveAndBelow (category, (int) Category::count))
        return;
    while (settings.categoryColours.size() < Category::count)
        settings.categoryColours.add (0);
    settings.categoryColours.set (category, (juce::int64) argb);
    Category::setCustomisation (settings.categoryNames, settings.categoryColours);
    saveSettings();
    sendChangeMessage();
}

int AppState::createCategory (const juce::String& name)
{
    for (int c = Category::firstCustom; c < Category::count; ++c)
        if (! Category::isUsed (c))
        {
            setCategoryName (c, name.trim().isNotEmpty() ? name : Category::key (c));
            return c;
        }
    return -1;
}

void AppState::deleteCategory (int category)
{
    if (category < Category::firstCustom || category >= Category::count)
        return;
    const auto keyName = Category::key (category), shown = Category::name (category);
    for (auto it = settings.categories.begin(); it != settings.categories.end();)
    {
        if (it->second == keyName || it->second == shown) it = settings.categories.erase (it);
        else                                              ++it;
    }
    while (settings.categoryColours.size() < Category::count)
        settings.categoryColours.add (0);
    settings.categoryColours.set (category, 0);
    setCategoryName (category, {});
}

void AppState::setLastSeenVersion (const juce::String& v)
{
    settings.lastSeenVersion = v;
    saveSettings();
}

//==============================================================================
// Carte des sons

std::shared_ptr<const MapData> AppState::getMap() const
{
    return map != nullptr && map->source == results ? map : nullptr;
}

void AppState::requestMap()
{
    if (results == nullptr || getMap() != nullptr || mapRequestedFor == results)
        return;

    mapRequestedFor = results;
    mapStop.store (true);
    mapper.removeAllJobs (true, 10000);
    mapStop.store (false);
    mapping.store (true);
    mapProgress.store (0.0f);
    sendChangeMessage();

    auto source = results;
    auto flag = alive;

    mapper.addJob ([this, source, flag]
    {
        auto data = std::make_shared<MapData>();
        data->source = source;
        data->portraits.reserve (source->sounds.size());

        for (auto& s : source->sounds)
            data->portraits.push_back (SoundMap::describe (s));

        data->points = SoundMap::layout (data->portraits,
                                         [this] { return mapStop.load(); },
                                         [this] (float p) { mapProgress.store (p); });
        const auto complete = data->points.size() == source->sounds.size();

        juce::MessageManager::callAsync ([this, data, complete, flag]
        {
            if (! flag->load())
                return;

            if (complete)
                map = data;

            if (mapRequestedFor == data->source)
            {
                mapping.store (false);
                if (! complete)
                    mapRequestedFor = nullptr;
            }

            sendChangeMessage();
        });
    });
}

std::vector<SoundMap::Neighbour> AppState::similarTo (int sound, int k, bool onlyLibrary) const
{
    const auto m = getMap();

    if (m == nullptr || ! juce::isPositiveAndBelow (sound, (int) m->portraits.size()) || m->portraits[(size_t) sound].empty())
        return {};

    const auto& sounds = m->source->sounds;
    const auto& target = m->portraits[(size_t) sound];
    std::vector<std::pair<float, int>> all;

    for (int i = 0; i < (int) sounds.size(); ++i)
    {
        if (i == sound || m->portraits[(size_t) i].empty())
            continue;
        if (sounds[(size_t) i].exactHash != 0 && sounds[(size_t) i].exactHash == sounds[(size_t) sound].exactHash)
            continue;
        if (onlyLibrary && ! isInLibrary (i))
            continue;

        all.push_back ({ SoundMap::distance (target, m->portraits[(size_t) i]), i });
    }

    const auto count = juce::jmin (k, (int) all.size());
    std::partial_sort (all.begin(), all.begin() + count, all.end());

    std::vector<SoundMap::Neighbour> out;
    for (int i = 0; i < count; ++i)
        out.push_back ({ all[(size_t) i].second, SoundMap::closeness (all[(size_t) i].first) });
    return out;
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
    updateSelection();
    sendChangeMessage();
}

void AppState::keepAll (const DuplicateGroup& g)
{
    settings.decisions[g.key] = "both";
    saveSettings();
    updateSelection();
    sendChangeMessage();
}

void AppState::resetDecision (const DuplicateGroup& g)
{
    settings.decisions.erase (g.key);
    saveSettings();
    updateSelection();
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

//==============================================================================
// Tri

juce::String AppState::rootOf (const juce::String& path) const
{
    const juce::File f (path);
    for (auto& folder : settings.folders)
        if (f.isAChildOf (juce::File (folder)))
            return folder;
    return {};
}

void AppState::updateSort()
{
    suggestions.clear();
    kits.clear();
    suggestedGenres.clear();

    if (results != nullptr)
    {
        suggestions.reserve (results->sounds.size());
        kits.reserve (results->sounds.size());

        for (auto& s : results->sounds)
        {
            const auto root = rootOf (s.path);
            suggestions.push_back (classifier.suggest (s, root));

            // Le kit : premier dossier sous le dossier suivi (ou le dossier suivi lui-même).
            auto kit = s.getFile().getParentDirectory();
            if (root.isNotEmpty())
                while (kit.getParentDirectory() != juce::File (root) && kit.getFullPathName() != root && kit.isAChildOf (juce::File (root)))
                    kit = kit.getParentDirectory();

            const auto kitPath = kit.getFullPathName();
            kits.push_back (kitPath);

            if (suggestedGenres.count (kitPath) == 0)
                suggestedGenres[kitPath] = classifier.suggestGenre (s.path, root);
            else if (suggestedGenres[kitPath].isEmpty())
                suggestedGenres[kitPath] = classifier.suggestGenre (s.path, root);
        }
    }

    updateSelection();
}

void AppState::updateSelection()
{
    selected = results != nullptr ? LibraryBuilder::selectSounds (*results, settings.decisions) : std::vector<bool>();
}

int AppState::categoryOf (int i) const
{
    if (results == nullptr || ! juce::isPositiveAndBelow (i, (int) suggestions.size()))
        return Category::unsorted;

    if (auto it = settings.categories.find (results->sounds[(size_t) i].path); it != settings.categories.end())
        if (const auto id = Category::fromName (it->second); id >= 0)
            return id;

    return suggestions[(size_t) i].category;
}

bool AppState::isSure (int i) const
{
    if (results == nullptr || ! juce::isPositiveAndBelow (i, (int) suggestions.size()))
        return false;

    return settings.categories.count (results->sounds[(size_t) i].path) > 0 || suggestions[(size_t) i].sure;
}

Suggestion::Source AppState::sourceOf (int i) const
{
    if (results == nullptr || ! juce::isPositiveAndBelow (i, (int) suggestions.size()))
        return Suggestion::Source::none;

    if (settings.categories.count (results->sounds[(size_t) i].path) > 0)
        return Suggestion::Source::manual;

    return suggestions[(size_t) i].source;
}

bool AppState::isInLibrary (int i) const
{
    return juce::isPositiveAndBelow (i, (int) selected.size()) && selected[(size_t) i];
}

juce::String AppState::kitOf (int i) const
{
    return juce::isPositiveAndBelow (i, (int) kits.size()) ? kits[(size_t) i] : juce::String();
}

juce::String AppState::genreOfKit (const juce::String& kit) const
{
    if (auto it = settings.kitGenres.find (kit); it != settings.kitGenres.end())
        return it->second;
    if (auto it = suggestedGenres.find (kit); it != suggestedGenres.end())
        return it->second;
    return {};
}

bool AppState::isGenreManual (const juce::String& kit) const
{
    return settings.kitGenres.count (kit) > 0;
}

int AppState::countUnsureInLibrary() const
{
    int n = 0;
    for (int i = 0; i < (int) selected.size(); ++i)
        if (selected[(size_t) i] && ! isSure (i))
            ++n;
    return n;
}

void AppState::setCategory (const std::vector<int>& sounds, int category)
{
    if (results == nullptr)
        return;

    for (auto i : sounds)
        if (juce::isPositiveAndBelow (i, (int) results->sounds.size()))
            settings.categories[results->sounds[(size_t) i].path] = Category::key (category);

    saveSettings();
    sendChangeMessage();
}

void AppState::setKitGenre (const juce::String& kit, const juce::String& genre)
{
    if (genre.isEmpty())
        settings.kitGenres.erase (kit);
    else
        settings.kitGenres[kit] = genre;

    saveSettings();
    sendChangeMessage();
}

juce::File AppState::keywordsFile (bool genres) const
{
    return dataFolder.getChildFile (genres ? "genres.txt" : "categories.txt");
}

void AppState::reloadKeywords()
{
    classifier.loadFrom (dataFolder);
    updateSort();
    sendChangeMessage();
}

//==============================================================================
// Bibliothèque propre et Journal

LibraryPlan AppState::planLibrary (const juce::File& output) const
{
    if (results == nullptr)
        return {};

    std::vector<int> categories;
    categories.reserve (results->sounds.size());
    for (int i = 0; i < (int) results->sounds.size(); ++i)
        categories.push_back (categoryOf (i));

    auto plan = LibraryBuilder::plan (*results, selected, categories, output, settings.folders);
    LibraryBuilder::selectSounds (*results, settings.decisions, &plan.unverifiedGroups);
    return plan;
}

void AppState::setOutputFolder (const juce::File& f)
{
    settings.outputFolder = f.getFullPathName();
    saveSettings();
    sendChangeMessage();
}

bool AppState::startLibrary (const juce::File& output)
{
    if (building.load() || results == nullptr || scanner.isBusy())
        return false;

    auto plan = std::make_shared<LibraryPlan> (planLibrary (output));
    if (plan->problem.isNotEmpty())
        return false;

    setOutputFolder (output);
    building.store (true);
    buildStop.store (false);
    buildProgress.done = 0;
    buildProgress.total = (int) plan->toCopy.size();
    sendChangeMessage();

    builder.addJob ([this, plan, output, r = results, flag = alive]
    {
        auto entry = LibraryBuilder::run (*r, *plan, output, [this] { return buildStop.load(); }, &buildProgress);

        juce::MessageManager::callAsync ([this, entry, flag]
        {
            if (! flag->load())
                return;

            if (! entry.files.isEmpty() || entry.interrupted)
            {
                journal.insert (journal.begin(), entry);
                LibraryBuilder::saveJournal (dataFolder, journal);
            }

            lastBuildId = entry.id;
            if (entry.files.isEmpty() && ! entry.interrupted)
                lastBuildId.clear();

            building.store (false);
            sendChangeMessage();
        });
    });

    return true;
}

const JournalEntry* AppState::findEntry (const juce::String& id) const
{
    for (auto& e : journal)
        if (e.id == id)
            return &e;
    return nullptr;
}

bool AppState::undo (const juce::String& id, juce::String& error)
{
    for (auto& e : journal)
    {
        if (e.id != id || e.undone)
            continue;

        const auto ok = LibraryBuilder::undo (e, error);
        LibraryBuilder::saveJournal (dataFolder, journal);
        sendChangeMessage();
        return ok;
    }

    error = juce::String::fromUTF8 ("Création introuvable dans le journal.");
    return false;
}
