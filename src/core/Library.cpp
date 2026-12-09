#include "Library.h"

namespace dko::Library
{
namespace
{
    constexpr int cacheVersion = 1;   // à augmenter si le calcul des empreintes change
}

bool writeAtomically (const juce::File& target, const juce::String& text)
{
    if (! target.getParentDirectory().createDirectory())
        return false;

    // Écrit dans un fichier temporaire puis le renomme : jamais de fichier à moitié écrit.
    juce::TemporaryFile temp (target);

    if (! temp.getFile().replaceWithText (text, false, false, "\n"))
        return false;

    return temp.overwriteTargetFileWithTemporary();
}

juce::var parseFile (const juce::File& f)
{
    if (! f.existsAsFile())
        return {};

    return juce::JSON::parse (f.loadFileAsString());
}

juce::File defaultDataFolder()
{
    const auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
   #if JUCE_MAC
               .getChildFile ("Application Support")
   #endif
               ;
    const auto folder = base.getChildFile ("Twinless");
    migrateDataFolder (base.getChildFile ("DrumkitOrganizer"), folder);
    return folder;
}

bool migrateDataFolder (const juce::File& oldFolder, const juce::File& newFolder)
{
    // Renommage Drumkit Organizer → Twinless : réglages, cache, journal et mots-clés sont copiés
    // une seule fois. L'ancien dossier reste intact (retour possible à une ancienne version).
    if (newFolder.isDirectory() || ! oldFolder.isDirectory())
        return false;

    return oldFolder.copyDirectoryTo (newFolder);
}

Settings loadSettings (const juce::File& folder)
{
    Settings s;
    const auto json = parseFile (folder.getChildFile ("settings.json"));

    if (auto* list = json.getProperty ("folders", {}).getArray())
        for (auto& f : *list)
            s.folders.addIfNotAlreadyThere (f.toString());

    s.threshold = juce::jlimit (50.0f, 100.0f, (float) (double) json.getProperty ("threshold", 90.0));
    s.reduceAnimations = (bool) json.getProperty ("reduceAnimations", false);
    s.uiSounds = (bool) json.getProperty ("uiSounds", true);
    s.lastScan = (juce::int64) json.getProperty ("lastScan", 0);

    if (auto* d = json.getProperty ("decisions", {}).getDynamicObject())
        for (auto& p : d->getProperties())
            s.decisions[p.name.toString()] = p.value.toString();

    if (auto* c = json.getProperty ("categories", {}).getDynamicObject())
        for (auto& p : c->getProperties())
            s.categories[p.name.toString()] = p.value.toString();

    if (auto* c = json.getProperty ("kitGenres", {}).getDynamicObject())
        for (auto& p : c->getProperties())
            s.kitGenres[p.name.toString()] = p.value.toString();

    s.outputFolder = json.getProperty ("outputFolder", {}).toString();

    if (auto* list = json.getProperty ("favourites", {}).getArray())
        for (auto& f : *list)
            s.favourites.addIfNotAlreadyThere (f.toString());

    s.lastSeenVersion = json.getProperty ("lastSeenVersion", {}).toString();

    if (auto* list = json.getProperty ("categoryNames", {}).getArray())
        for (auto& f : *list)
            s.categoryNames.add (f.toString());
    if (auto* list = json.getProperty ("categoryColours", {}).getArray())
        for (auto& f : *list)
            s.categoryColours.add ((juce::int64) f);
    if (auto* list = json.getProperty ("shortlist", {}).getArray())
        for (auto& f : *list)
            s.shortlist.addIfNotAlreadyThere (f.toString());
    s.defaultZoom = juce::jlimit (0.0f, 2.0f, (float) (double) json.getProperty ("defaultZoom", 0.0));
    return s;
}

bool saveSettings (const juce::File& folder, const Settings& s)
{
    auto* root = new juce::DynamicObject();
    juce::Array<juce::var> folders;
    for (auto& f : s.folders)
        folders.add (f);

    auto* decisions = new juce::DynamicObject();
    for (auto& [key, value] : s.decisions)
        decisions->setProperty (key, value);

    root->setProperty ("folders", folders);
    root->setProperty ("threshold", s.threshold);
    root->setProperty ("reduceAnimations", s.reduceAnimations);
    root->setProperty ("uiSounds", s.uiSounds);
    root->setProperty ("lastScan", s.lastScan);
    root->setProperty ("decisions", juce::var (decisions));

    auto* categories = new juce::DynamicObject();
    for (auto& [path, category] : s.categories)
        categories->setProperty (path, category);
    root->setProperty ("categories", juce::var (categories));

    auto* kitGenres = new juce::DynamicObject();
    for (auto& [kit, genre] : s.kitGenres)
        kitGenres->setProperty (kit, genre);
    root->setProperty ("kitGenres", juce::var (kitGenres));
    root->setProperty ("outputFolder", s.outputFolder);

    juce::Array<juce::var> favourites;
    for (auto& f : s.favourites)
        favourites.add (f);
    root->setProperty ("favourites", favourites);
    root->setProperty ("lastSeenVersion", s.lastSeenVersion);

    juce::Array<juce::var> names, colours, shortlist;
    for (auto& n : s.categoryNames)    names.add (n);
    for (auto c : s.categoryColours)   colours.add (c);
    for (auto& f : s.shortlist)        shortlist.add (f);
    root->setProperty ("categoryNames", names);
    root->setProperty ("categoryColours", colours);
    root->setProperty ("shortlist", shortlist);
    root->setProperty ("defaultZoom", s.defaultZoom);

    return writeAtomically (folder.getChildFile ("settings.json"), juce::JSON::toString (juce::var (root)));
}

juce::var toVar (const SoundInfo& s)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("path", s.path);
    o->setProperty ("size", s.fileSize);
    o->setProperty ("modified", s.modTime);
    o->setProperty ("format", s.format);
    o->setProperty ("rate", s.sampleRate);
    o->setProperty ("bits", s.bitDepth);
    o->setProperty ("channels", s.channels);
    o->setProperty ("duration", s.duration);
    o->setProperty ("active", s.activeDuration);
    o->setProperty ("peakDb", s.peakDb);
    o->setProperty ("readable", s.readable);
    o->setProperty ("exact", juce::String::toHexString ((juce::int64) s.exactHash));
    o->setProperty ("fp", juce::Base64::toBase64 (s.fingerprint.data(), s.fingerprint.size()));
    return juce::var (o);
}

SoundInfo fromVar (const juce::var& v)
{
    SoundInfo s;
    s.path = v.getProperty ("path", {}).toString();
    s.fileSize = (juce::int64) v.getProperty ("size", 0);
    s.modTime = (juce::int64) v.getProperty ("modified", 0);
    s.format = v.getProperty ("format", {}).toString();
    s.sampleRate = v.getProperty ("rate", 0.0);
    s.bitDepth = v.getProperty ("bits", 0);
    s.channels = v.getProperty ("channels", 0);
    s.duration = v.getProperty ("duration", 0.0);
    s.activeDuration = v.getProperty ("active", 0.0);
    s.peakDb = (float) (double) v.getProperty ("peakDb", -100.0);
    s.readable = v.getProperty ("readable", false);
    s.exactHash = (juce::uint64) v.getProperty ("exact", "0").toString().getHexValue64();

    juce::MemoryOutputStream fp;
    if (juce::Base64::convertFromBase64 (fp, v.getProperty ("fp", {}).toString()))
    {
        auto* data = static_cast<const juce::uint8*> (fp.getData());
        s.fingerprint.assign (data, data + fp.getDataSize());
    }

    if (s.fingerprint.size() % Fingerprint::valuesPerFrame != 0)
        s.fingerprint.clear();

    return s;
}

std::vector<SoundInfo> loadCache (const juce::File& folder)
{
    std::vector<SoundInfo> sounds;
    const auto json = parseFile (folder.getChildFile ("cache.json"));

    if ((int) json.getProperty ("version", 0) != cacheVersion)
        return sounds;   // ancien format : tout sera réanalysé

    if (auto* list = json.getProperty ("sounds", {}).getArray())
    {
        sounds.reserve ((size_t) list->size());
        for (auto& item : *list)
        {
            auto s = fromVar (item);
            if (s.path.isNotEmpty())
                sounds.push_back (std::move (s));
        }
    }

    return sounds;
}

bool saveCache (const juce::File& folder, const std::vector<SoundInfo>& sounds)
{
    juce::Array<juce::var> list;
    list.ensureStorageAllocated ((int) sounds.size());
    for (auto& s : sounds)
        list.add (toVar (s));

    auto* root = new juce::DynamicObject();
    root->setProperty ("version", cacheVersion);
    root->setProperty ("sounds", list);

    const auto text = juce::JSON::toString (juce::var (root),
                                            juce::JSON::FormatOptions{}.withSpacing (juce::JSON::Spacing::none).withMaxDecimalPlaces (6));
    return writeAtomically (folder.getChildFile ("cache.json"), text);
}
} // namespace dko::Library
