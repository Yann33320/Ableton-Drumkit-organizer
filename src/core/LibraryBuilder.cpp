#include "LibraryBuilder.h"
#include "Classifier.h"
#include <numeric>
#include <set>

namespace dko::LibraryBuilder
{
namespace
{
    constexpr juce::int64 diskMargin = 50 * 1024 * 1024;   // on garde toujours 50 Mo libres

    struct Components
    {
        explicit Components (size_t n) : parent (n) { std::iota (parent.begin(), parent.end(), 0); }
        int find (int x) { while (parent[(size_t) x] != x) x = parent[(size_t) x] = parent[(size_t) parent[(size_t) x]]; return x; }
        void join (int a, int b) { parent[(size_t) find (a)] = find (b); }
        std::vector<int> parent;
    };

    juce::String hashKey (const SoundInfo& s)
    {
        return s.exactHash != 0 ? juce::String::toHexString ((juce::int64) s.exactHash) : juce::String();
    }

    // Ce qui est déjà dans la bibliothèque : lu dans son fichier d'inventaire.
    struct Manifest
    {
        struct Entry { juce::String source, destination, hash; juce::int64 size = 0; };
        std::vector<Entry> entries;

        static Manifest load (const juce::File& output)
        {
            Manifest m;
            const auto json = Library::parseFile (output.getChildFile (manifestName));
            if (auto* list = json.getProperty ("files", {}).getArray())
                for (auto& v : *list)
                    m.entries.push_back ({ v.getProperty ("source", {}).toString(), v.getProperty ("dest", {}).toString(),
                                           v.getProperty ("hash", {}).toString(), (juce::int64) v.getProperty ("size", 0) });
            return m;
        }

        bool save (const juce::File& output) const
        {
            juce::Array<juce::var> list;
            for (auto& e : entries)
            {
                auto* o = new juce::DynamicObject();
                o->setProperty ("source", e.source);
                o->setProperty ("dest", e.destination);
                o->setProperty ("hash", e.hash);
                o->setProperty ("size", e.size);
                list.add (juce::var (o));
            }

            auto* root = new juce::DynamicObject();
            root->setProperty ("info", juce::String::fromUTF8 ("Inventaire de la bibliothèque propre créée par Drumkit Organizer. Ne pas modifier."));
            root->setProperty ("files", list);
            return Library::writeAtomically (output.getChildFile (manifestName), juce::JSON::toString (juce::var (root)));
        }
    };

    juce::String keptPathFor (const DuplicateGroup& g, const ScanResults& r, const std::map<juce::String, juce::String>& decisions)
    {
        if (auto it = decisions.find (g.key); it != decisions.end() && it->second.startsWith ("keep:"))
            return it->second.fromFirstOccurrenceOf ("keep:", false, false);
        return r.sounds[(size_t) g.members.front()].path;
    }

    // Le dossier existant le plus proche (pour connaître la place libre d'un dossier pas encore créé).
    juce::File existingAncestor (juce::File f)
    {
        while (! f.isDirectory() && f.getParentDirectory() != f)
            f = f.getParentDirectory();
        return f;
    }
}

std::vector<bool> selectSounds (const ScanResults& r, const std::map<juce::String, juce::String>& decisions, int* unverified)
{
    const auto n = r.sounds.size();
    std::vector<bool> selected (n, false);
    Components components (n);

    std::map<juce::String, int> indexOfPath;
    for (size_t i = 0; i < n; ++i)
        indexOfPath[r.sounds[i].path] = (int) i;

    // Exemplaire conseillé ou choisi pour chaque ensemble de sons identiques, avec sa priorité :
    // 1 conseillé (exact), 2 choisi (exact), 3 conseillé (quasi / même nom), 4 choisi (quasi / même nom).
    std::map<int, std::pair<int, int>> keeperOfRoot;   // racine → (priorité, son gardé)
    std::vector<std::pair<int, int>> wishes;           // (son gardé, priorité), à rattacher après les unions
    std::map<int, int> exactChoice;                    // son → exemplaire choisi dans son groupe exact

    if (unverified != nullptr)
        *unverified = 0;

    for (auto& g : r.groups)
    {
        if (g.members.empty())
            continue;

        const auto decision = decisions.find (g.key);
        const auto decided = decision != decisions.end();
        const auto keepAll = decided && decision->second == "both";

        if (! decided && unverified != nullptr)
            ++*unverified;

        // « Même nom » : des sons différents. Sans décision, on les garde tous.
        if (keepAll || (g.type == GroupType::sameName && ! decided))
            continue;

        for (auto m : g.members)
            components.join (m, g.members.front());

        auto keeper = g.members.front();
        if (auto it = indexOfPath.find (keptPathFor (g, r, decisions)); it != indexOfPath.end())
            keeper = it->second;

        const auto priority = (g.type == GroupType::exact ? 1 : 3) + (decided ? 1 : 0);
        wishes.push_back ({ keeper, priority });

        if (g.type == GroupType::exact)
            for (auto m : g.members)
                exactChoice[m] = keeper;
    }

    for (auto& [sound, priority] : wishes)
    {
        const auto root = components.find (sound);
        auto it = keeperOfRoot.find (root);
        if (it == keeperOfRoot.end() || priority > it->second.first)
            keeperOfRoot[root] = { priority, sound };
    }

    for (size_t i = 0; i < n; ++i)
    {
        if (! r.sounds[i].readable)
            continue;

        const auto root = components.find ((int) i);
        auto it = keeperOfRoot.find (root);

        if (it == keeperOfRoot.end())
        {
            selected[i] = true;   // son sans doublon : copié tel quel
            continue;
        }

        // Le conseillé d'un groupe quasi est le représentant d'un groupe exact : on prend alors
        // l'exemplaire choisi dans ce groupe exact. Un choix explicite dans le groupe quasi est respecté.
        auto keeper = it->second.second;
        if (auto e = exactChoice.find (keeper); e != exactChoice.end() && it->second.first == 3)
            keeper = e->second;

        selected[i] = (int) i == keeper;
    }

    return selected;
}

LibraryPlan plan (const ScanResults& r, const std::vector<bool>& selected, const std::vector<int>& categoryOf,
                  const juce::File& output, const juce::StringArray& watched)
{
    LibraryPlan p;

    for (size_t i = 0; i < r.sounds.size(); ++i)
    {
        if (! r.sounds[i].readable)
            ++p.unreadable;
        else if (i >= selected.size() || ! selected[i])
            ++p.duplicatesLeftOut;
    }

    if (output.getFullPathName().isEmpty())
    {
        p.problem = juce::String::fromUTF8 ("Choisissez le dossier où créer la bibliothèque propre.");
        return p;
    }

    // La bibliothèque ne doit pas être dans un dossier suivi : le scan suivant y verrait des doublons.
    for (auto& w : watched)
    {
        const juce::File f (w);
        if (output == f || output.isAChildOf (f))
        {
            p.problem = juce::String::fromUTF8 ("Ce dossier est à l'intérieur de vos dossiers de samples : choisissez-en un autre, à part.");
            return p;
        }
        if (f.isAChildOf (output))
        {
            p.problem = juce::String::fromUTF8 ("Ce dossier contient vos dossiers de samples : choisissez un dossier vide, à part.");
            return p;
        }
    }

    if (output.existsAsFile())
    {
        p.problem = juce::String::fromUTF8 ("C'est un fichier, pas un dossier.");
        return p;
    }

    const auto manifest = Manifest::load (output);
    std::set<juce::String> sources, hashes, taken;

    for (auto& e : manifest.entries)
    {
        if (! output.getChildFile (e.destination).existsAsFile())
            continue;
        sources.insert (e.source);
        if (e.hash.isNotEmpty())
            hashes.insert (e.hash);
    }

    for (size_t i = 0; i < r.sounds.size(); ++i)
    {
        if (i >= selected.size() || ! selected[i])
            continue;

        const auto& s = r.sounds[i];
        const auto hash = hashKey (s);

        if (sources.count (s.path) > 0 || (hash.isNotEmpty() && hashes.count (hash) > 0))
        {
            ++p.alreadyThere;
            continue;
        }

        const auto category = i < categoryOf.size() ? juce::jlimit (0, (int) Category::unsorted, categoryOf[i]) : (int) Category::unsorted;
        const auto file = s.getFile();

        // Catégorie, puis un sous-dossier au nom du drumkit d'origine (premier dossier sous le dossier suivi).
        juce::String kit;
        for (auto& w : watched)
        {
            const juce::File root (w);
            if (file.isAChildOf (root))
            {
                const auto rel = file.getRelativePathFrom (root).replaceCharacter ('\\', '/');
                kit = rel.containsChar ('/') ? rel.upToFirstOccurrenceOf ("/", false, false) : root.getFileName();
                break;
            }
        }
        const auto folder = Category::name (category) + (kit.isNotEmpty() ? "/" + kit : juce::String());

        // Nom d'origine ; « _2 », « _3 »… si un autre son porte déjà ce nom dans ce dossier.
        juce::String destination;
        for (int n = 1;; ++n)
        {
            const auto name = n == 1 ? file.getFileName()
                                     : file.getFileNameWithoutExtension() + "_" + juce::String (n) + file.getFileExtension();
            destination = folder + "/" + name;
            if (taken.count (destination.toLowerCase()) == 0 && ! output.getChildFile (destination).exists())
                break;
        }

        taken.insert (destination.toLowerCase());
        if (hash.isNotEmpty())
            hashes.insert (hash);   // deux sons identiques non groupés : copiés une seule fois

        p.toCopy.push_back ({ (int) i, category, destination });
        p.bytesNeeded += s.fileSize;
        ++p.perCategory[(size_t) category];
    }

    p.bytesFree = existingAncestor (output).getBytesFreeOnVolume();

    if (p.bytesFree >= 0 && p.bytesNeeded + diskMargin > p.bytesFree)
        p.problem = juce::String::fromUTF8 ("Pas assez de place sur ce disque.");

    return p;
}

JournalEntry run (const ScanResults& r, const LibraryPlan& p, const juce::File& output,
                  const std::function<bool()>& shouldStop, Progress* progress)
{
    JournalEntry entry;
    entry.date = juce::Time::currentTimeMillis();
    entry.id = juce::String (entry.date) + "-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt());
    entry.output = output.getFullPathName();

    if (progress != nullptr)
    {
        progress->total = (int) p.toCopy.size();
        progress->done = 0;
    }

    if (p.problem.isNotEmpty() || ! output.createDirectory())
        return entry;

    auto manifest = Manifest::load (output);
    int sinceSave = 0;

    for (auto& item : p.toCopy)
    {
        if (shouldStop && shouldStop())
        {
            entry.interrupted = true;
            break;
        }

        const auto& s = r.sounds[(size_t) item.sound];
        const auto source = s.getFile();
        const auto target = output.getChildFile (item.destination);

        if (source.existsAsFile() && ! target.exists() && target.getParentDirectory().createDirectory())
        {
            // Copie vers un fichier temporaire, puis renommage : une coupure ne laisse rien à moitié écrit.
            const auto temp = target.getSiblingFile (target.getFileName() + ".dko-tmp");
            temp.deleteFile();

            if (source.copyFileTo (temp) && temp.moveFileTo (target))
            {
                entry.files.add (item.destination);
                entry.bytes += s.fileSize;
                manifest.entries.push_back ({ s.path, item.destination, hashKey (s), s.fileSize });

                if (++sinceSave >= 200)
                {
                    manifest.save (output);
                    sinceSave = 0;
                }
            }
            else
            {
                temp.deleteFile();
            }
        }

        if (progress != nullptr)
            ++progress->done;
    }

    manifest.save (output);
    return entry;
}

bool undo (JournalEntry& entry, juce::String& error)
{
    const juce::File output (entry.output);
    std::set<juce::String> removed;
    int failures = 0;

    for (auto& rel : entry.files)
    {
        const auto f = output.getChildFile (rel);
        if (! f.existsAsFile() || f.deleteFile())
            removed.insert (rel);
        else
            ++failures;
    }

    // Mise à jour de l'inventaire, puis suppression des dossiers de catégorie vidés.
    auto manifest = Manifest::load (output);
    std::vector<Manifest::Entry> remaining;
    for (auto& e : manifest.entries)
        if (removed.count (e.destination) == 0)
            remaining.push_back (e);
    manifest.entries = std::move (remaining);

    if (output.isDirectory())
    {
        // Dossiers de kit puis de catégorie devenus vides.
        for (auto& rel : removed)
            for (auto dir = output.getChildFile (rel).getParentDirectory(); dir.isAChildOf (output); dir = dir.getParentDirectory())
            {
                if (! dir.isDirectory() || dir.getNumberOfChildFiles (juce::File::findFilesAndDirectories, "*") > 0)
                    break;
                dir.deleteFile();
            }

        if (manifest.entries.empty())
        {
            output.getChildFile (manifestName).deleteFile();
            if (output.getNumberOfChildFiles (juce::File::findFilesAndDirectories, "*") == 0)
                output.deleteFile();
        }
        else
        {
            manifest.save (output);
        }
    }

    if (failures > 0)
    {
        error = juce::String (failures) + juce::String::fromUTF8 (" fichier(s) n'ont pas pu être supprimés (ouverts ailleurs ?).");
        return false;
    }

    entry.undone = true;
    return true;
}

std::vector<JournalEntry> loadJournal (const juce::File& dataFolder)
{
    std::vector<JournalEntry> entries;
    const auto json = Library::parseFile (dataFolder.getChildFile ("journal.json"));

    if (auto* list = json.getProperty ("entries", {}).getArray())
    {
        for (auto& v : *list)
        {
            JournalEntry e;
            e.id = v.getProperty ("id", {}).toString();
            e.date = (juce::int64) v.getProperty ("date", 0);
            e.output = v.getProperty ("output", {}).toString();
            e.bytes = (juce::int64) v.getProperty ("bytes", 0);
            e.interrupted = (bool) v.getProperty ("interrupted", false);
            e.undone = (bool) v.getProperty ("undone", false);
            if (auto* files = v.getProperty ("files", {}).getArray())
                for (auto& f : *files)
                    e.files.add (f.toString());
            if (e.id.isNotEmpty())
                entries.push_back (std::move (e));
        }
    }

    return entries;
}

bool saveJournal (const juce::File& dataFolder, const std::vector<JournalEntry>& entries)
{
    juce::Array<juce::var> list;
    for (auto& e : entries)
    {
        auto* o = new juce::DynamicObject();
        juce::Array<juce::var> files;
        for (auto& f : e.files)
            files.add (f);

        o->setProperty ("id", e.id);
        o->setProperty ("date", e.date);
        o->setProperty ("output", e.output);
        o->setProperty ("bytes", e.bytes);
        o->setProperty ("interrupted", e.interrupted);
        o->setProperty ("undone", e.undone);
        o->setProperty ("files", files);
        list.add (juce::var (o));
    }

    auto* root = new juce::DynamicObject();
    root->setProperty ("entries", list);
    return Library::writeAtomically (dataFolder.getChildFile ("journal.json"), juce::JSON::toString (juce::var (root)));
}
} // namespace dko::LibraryBuilder
