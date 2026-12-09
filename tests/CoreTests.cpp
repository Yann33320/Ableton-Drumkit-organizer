// Tests automatiques du moteur (empreintes, doublons, cache, scan, tri, bibliothèque propre).
// Lancés par GitHub à chaque modification, sur Mac et sur Windows.
// Les sons de test sont générés à la volée : aucun fichier audio dans le dépôt.

#include "../src/core/LibraryBuilder.h"
#include "../src/core/Classifier.h"
#include "../src/core/SoundMap.h"
#include "../src/core/Kit.h"
#include "../src/core/SampleTools.h"
#include "../src/core/DrumSynth.h"
#include "../src/core/Library.h"
#include "../src/SequencerEngine.h"
#include "../src/SelfUpdate.h"

using namespace dko;

namespace
{
    constexpr double rate = 44100.0;

    // Un kick synthétique : sinus qui descend en fréquence, avec une décroissance.
    juce::AudioBuffer<float> makeKick (float endHz, float decaySeconds, double sampleRate = rate, float gain = 0.9f)
    {
        const auto length = (int) (sampleRate * 0.6);
        juce::AudioBuffer<float> b (2, length);
        double phase = 0.0;

        for (int i = 0; i < length; ++i)
        {
            const auto t = i / sampleRate;
            const auto hz = endHz + (180.0 - endHz) * std::exp (-t * 30.0);
            phase += juce::MathConstants<double>::twoPi * hz / sampleRate;
            const auto click = i < (int) (0.002 * sampleRate) ? 0.3 * std::sin (phase * 9.0) : 0.0;
            const auto v = (float) ((std::sin (phase) + click) * std::exp (-t / decaySeconds)) * gain;
            b.setSample (0, i, v);
            b.setSample (1, i, v);
        }

        return b;
    }

    juce::AudioBuffer<float> makeSnare (double sampleRate = rate)
    {
        const auto length = (int) (sampleRate * 0.4);
        juce::AudioBuffer<float> b (2, length);
        juce::Random random (42);

        for (int i = 0; i < length; ++i)
        {
            const auto t = i / sampleRate;
            const auto v = (float) ((0.6 * (random.nextFloat() * 2.0f - 1.0f) + 0.4 * std::sin (juce::MathConstants<double>::twoPi * 190.0 * t))
                                    * std::exp (-t / 0.08)) * 0.8f;
            b.setSample (0, i, v);
            b.setSample (1, i, v);
        }

        return b;
    }

    // Charleston fermée : bruit filtré vers les aigus, très courte.
    juce::AudioBuffer<float> makeHat (double sampleRate = rate)
    {
        const auto length = (int) (sampleRate * 0.12);
        juce::AudioBuffer<float> b (2, length);
        juce::Random random (7);
        float previous = 0.0f;

        for (int i = 0; i < length; ++i)
        {
            const auto t = i / sampleRate;
            const auto noise = random.nextFloat() * 2.0f - 1.0f;
            const auto v = (float) ((noise - previous) * 0.5 * std::exp (-t / 0.03));   // dérivée = passe-haut
            previous = noise;
            b.setSample (0, i, v);
            b.setSample (1, i, v);
        }

        return b;
    }

    juce::AudioBuffer<float> withLeadingSilence (const juce::AudioBuffer<float>& src, double seconds, double sampleRate = rate)
    {
        const auto pad = (int) (seconds * sampleRate);
        juce::AudioBuffer<float> b (src.getNumChannels(), src.getNumSamples() + pad);
        b.clear();
        for (int ch = 0; ch < src.getNumChannels(); ++ch)
            b.copyFrom (ch, pad, src, ch, 0, src.getNumSamples());
        return b;
    }

    bool writeAudio (juce::AudioFormat& format, const juce::File& file, const juce::AudioBuffer<float>& b,
                     double sampleRate, int bits, int quality = 0)
    {
        file.getParentDirectory().createDirectory();
        file.deleteFile();

        std::unique_ptr<juce::OutputStream> out = std::make_unique<juce::FileOutputStream> (file);
        auto writer = format.createWriterFor (out, juce::AudioFormatWriterOptions{}
                                                       .withSampleRate (sampleRate)
                                                       .withNumChannels (b.getNumChannels())
                                                       .withBitsPerSample (bits)
                                                       .withQualityOptionIndex (quality));
        return writer != nullptr && writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }

    juce::String hashFolder (const juce::File& dir)
    {
        juce::String all;
        for (const auto& item : juce::RangedDirectoryIterator (dir, true, "*", juce::File::findFiles))
        {
            juce::MemoryBlock data;
            item.getFile().loadFileAsData (data);
            all << item.getFile().getFullPathName() << ":" << juce::String::toHexString ((juce::int64) data.toBase64Encoding().hashCode64()) << "\n";
        }
        return all;
    }
}

//==============================================================================
class NameTests final : public juce::UnitTest
{
public:
    NameTests() : juce::UnitTest (juce::String::fromUTF8 ("Noms simplifiés"), "dko") {}

    void runTest() override
    {
        beginTest (juce::String::fromUTF8 ("Suffixes de copie, casse, séparateurs"));
        expectEquals (DuplicateFinder::normaliseName ("Kick (1).WAV"), juce::String ("kick"));
        expectEquals (DuplicateFinder::normaliseName ("kick copy.wav"), juce::String ("kick"));
        expectEquals (DuplicateFinder::normaliseName ("KICK - Copie.wav"), juce::String ("kick"));
        expectEquals (DuplicateFinder::normaliseName ("Kick copy 2.aif"), juce::String ("kick"));
        expectEquals (DuplicateFinder::normaliseName ("Big__Kick--01.wav"), juce::String ("big kick 01"));
        expectEquals (DuplicateFinder::normaliseName ("Kick 2.wav"), juce::String ("kick 2"));
        expectEquals (DuplicateFinder::normaliseName ("Kick (Hard).wav"), juce::String ("kick (hard)"));
    }
};

//==============================================================================
class DetectionTests final : public juce::UnitTest
{
public:
    DetectionTests() : juce::UnitTest (juce::String::fromUTF8 ("Détection des doublons"), "dko") {}

    void runTest() override
    {
        juce::TemporaryFile tempDir;
        const auto root = tempDir.getFile();
        const auto kits = root.getChildFile ("Kits");
        const auto data = root.getChildFile ("Data");

        juce::WavAudioFormat wav;
        juce::FlacAudioFormat flac;
        juce::OggVorbisAudioFormat ogg;

        const auto kick = makeKick (50.0f, 0.18f);
        const auto otherKick = makeKick (62.0f, 0.10f);

        beginTest (juce::String::fromUTF8 ("Préparation des sons de test"));
        expect (writeAudio (wav,  kits.getChildFile ("Pack A/Kick A.wav"), kick, rate, 24));
        expect (kits.getChildFile ("Pack B").createDirectory());
        expect (kits.getChildFile ("Pack A/Kick A.wav").copyFileTo (kits.getChildFile ("Pack B/kick a copy.wav")));
        expect (writeAudio (wav,  kits.getChildFile ("Pack C/Boom.wav"), withLeadingSilence (kick, 0.2), rate, 24));
        expect (writeAudio (flac, kits.getChildFile ("Pack C/Kick A.flac"), kick, rate, 16));
        expect (writeAudio (ogg,  kits.getChildFile ("Pack D/Kick A lossy.ogg"), kick, rate, 16, 6));

        auto quieter = kick;
        quieter.applyGain (juce::Decibels::decibelsToGain (-6.0f));
        expect (writeAudio (wav, kits.getChildFile ("Pack D/Kick quiet.wav"), quieter, rate, 24));
        expect (writeAudio (wav, kits.getChildFile ("Pack E/Kick 48k.wav"), makeKick (50.0f, 0.18f, 48000.0), 48000.0, 24));
        expect (writeAudio (wav, kits.getChildFile ("Pack E/Other kick.wav"), otherKick, rate, 24));
        expect (writeAudio (wav, kits.getChildFile ("Pack F/Kick A.wav"), makeSnare(), rate, 16));
        expect (kits.getChildFile ("Pack F/broken.wav").replaceWithText ("ceci n'est pas un son"));
        expect (kits.getChildFile ("Pack F/notes.txt").replaceWithText (juce::String::fromUTF8 ("à ignorer")));

        const auto before = hashFolder (kits);

        beginTest (juce::String::fromUTF8 ("Scan complet"));
        ScanEngine engine;
        auto r = engine.scan ({ kits.getFullPathName() }, 90.0f, {});
        expect (r != nullptr);
        if (r == nullptr)
            return;

        expectEquals ((int) r->sounds.size(), 10);
        expectEquals (r->added, 10);
        expectEquals (r->unreadable, 1);

        const auto indexOf = [&] (const juce::String& relative)
        {
            const auto path = kits.getChildFile (relative).getFullPathName();
            for (int i = 0; i < (int) r->sounds.size(); ++i)
                if (r->sounds[(size_t) i].path == path)
                    return i;
            return -1;
        };

        const auto find = [&] (GroupType type, int member) -> const DuplicateGroup*
        {
            for (auto& g : r->groups)
                if (g.type == type && std::find (g.members.begin(), g.members.end(), member) != g.members.end())
                    return &g;
            return nullptr;
        };

        // Tableau des ressemblances, utile pour régler le seuil.
        {
            const auto& ref = r->sounds[(size_t) indexOf ("Pack A/Kick A.wav")];
            for (auto& s : r->sounds)
                logMessage ("  " + juce::String (Fingerprint::similarity (ref, s), 1) + " %  " + s.path.fromLastOccurrenceOf ("Kits", false, false));
        }

        beginTest (juce::String::fromUTF8 ("Doublons exacts : copie renommée et silence ajouté"));
        const auto* exact = find (GroupType::exact, indexOf ("Pack A/Kick A.wav"));
        expect (exact != nullptr);
        if (exact != nullptr)
        {
            expectEquals ((int) exact->members.size(), 3);
            expect (find (GroupType::exact, indexOf ("Pack B/kick a copy.wav")) == exact);
            expect (find (GroupType::exact, indexOf ("Pack C/Boom.wav")) == exact);
        }

        beginTest (juce::String::fromUTF8 ("Quasi-doublons : FLAC 16 bits, OGG, −6 dB, 48 kHz"));
        const auto* keeperGroup = exact != nullptr ? find (GroupType::near, exact->members.front()) : nullptr;
        expect (keeperGroup != nullptr);
        if (keeperGroup != nullptr)
        {
            for (auto file : { "Pack C/Kick A.flac", "Pack D/Kick A lossy.ogg", "Pack D/Kick quiet.wav", "Pack E/Kick 48k.wav" })
                expect (find (GroupType::near, indexOf (file)) == keeperGroup, juce::String ("absent du groupe : ") + file);

            expect (keeperGroup->score >= 90.0f);
            // Un seul exemplaire du groupe exact dans le groupe quasi.
            expectEquals ((int) keeperGroup->members.size(), 5);
            // Le conseillé est un WAV 24 bits, pas l'OGG ni le FLAC 16 bits.
            const auto& keeper = r->sounds[(size_t) keeperGroup->members.front()];
            expectEquals (keeper.format, juce::String ("WAV"));
            expectEquals (keeper.bitDepth, 24);
        }

        beginTest (juce::String::fromUTF8 ("Sons différents non signalés"));
        expect (find (GroupType::near, indexOf ("Pack E/Other kick.wav")) == nullptr);
        expect (find (GroupType::near, indexOf ("Pack F/Kick A.wav")) == nullptr);
        expect (find (GroupType::exact, indexOf ("Pack F/broken.wav")) == nullptr);

        beginTest (juce::String::fromUTF8 ("Même nom, sons différents"));
        const auto* sameName = find (GroupType::sameName, indexOf ("Pack F/Kick A.wav"));
        expect (sameName != nullptr);
        if (sameName != nullptr)
            expectEquals ((int) sameName->members.size(), 2);   // le kick (un seul exemplaire) et la caisse claire

        beginTest (juce::String::fromUTF8 ("Le dossier d'origine n'est jamais modifié"));
        expectEquals (hashFolder (kits), before);

        beginTest (juce::String::fromUTF8 ("Bibliothèque propre : un seul exemplaire de chaque son"));
        {
            int unverified = 0;
            const auto selected = LibraryBuilder::selectSounds (*r, {}, &unverified);
            expectEquals (unverified, (int) r->groups.size());

            Classifier classifier;
            std::vector<int> categories;
            for (auto& s : r->sounds)
                categories.push_back (classifier.suggest (s, kits.getFullPathName()).category);

            // Une bibliothèque dans un dossier suivi est refusée.
            expect (LibraryBuilder::plan (*r, selected, categories, kits.getChildFile ("Propre"), { kits.getFullPathName() }).problem.isNotEmpty());

            const auto out = root.getChildFile (juce::String::fromUTF8 ("Bibliothèque propre"));
            auto p = LibraryBuilder::plan (*r, selected, categories, out, { kits.getFullPathName() });
            expect (p.problem.isEmpty(), p.problem);
            // Le kick (9 copies en tout : exactes et quasi), l'autre kick, la caisse claire nommée « Kick A ».
            expectEquals ((int) p.toCopy.size(), 3);
            expectEquals (p.duplicatesLeftOut, 6);
            expectEquals (p.unreadable, 1);

            auto entry = LibraryBuilder::run (*r, p, out);
            expectEquals (entry.files.size(), 3);
            // Conseillé pour le kick : le WAV 24 bits en 48 kHz (meilleure qualité), copié à l'identique.
            expect (out.getChildFile ("Kick/Pack E/Kick 48k.wav").existsAsFile());
            expect (out.getChildFile ("Kick/Pack F/Kick A.wav").existsAsFile());   // la caisse claire nommée « Kick A »
            expect (! out.getChildFile ("Kick/Pack E/Kick 48k.wav.dko-tmp").exists());

            juce::MemoryBlock original, copy;
            kits.getChildFile ("Pack E/Kick 48k.wav").loadFileAsData (original);
            out.getChildFile ("Kick/Pack E/Kick 48k.wav").loadFileAsData (copy);
            expect (original == copy);

            beginTest (juce::String::fromUTF8 ("Bibliothèque propre : recréer n'ajoute que les sons manquants"));
            auto again = LibraryBuilder::plan (*r, selected, categories, out, { kits.getFullPathName() });
            expectEquals ((int) again.toCopy.size(), 0);
            expectEquals (again.alreadyThere, 3);

            beginTest (juce::String::fromUTF8 ("Bibliothèque propre : décisions de l'utilisateur"));
            std::map<juce::String, juce::String> decisions;
            for (auto& g : r->groups)
                if (g.type == GroupType::near)
                    decisions[g.key] = "both";   // « en fait des sons différents »
            const auto keepAllNear = LibraryBuilder::selectSounds (*r, decisions);
            expectEquals ((int) std::count (keepAllNear.begin(), keepAllNear.end(), true), 7);

            decisions.clear();
            for (auto& g : r->groups)
                if (g.type == GroupType::near)
                    decisions[g.key] = "keep:" + kits.getChildFile ("Pack C/Kick A.flac").getFullPathName();
            const auto keepFlac = LibraryBuilder::selectSounds (*r, decisions);
            expect (keepFlac[(size_t) indexOf ("Pack C/Kick A.flac")]);
            expect (! keepFlac[(size_t) indexOf ("Pack E/Kick 48k.wav")]);
            expectEquals ((int) std::count (keepFlac.begin(), keepFlac.end(), true), 3);

            // Garder « Kick A.wav » : même nom que la caisse claire, mais chacun dans le dossier de son kit.
            for (auto& [key, value] : decisions)
                value = "keep:" + kits.getChildFile ("Pack A/Kick A.wav").getFullPathName();
            const auto keepA = LibraryBuilder::selectSounds (*r, decisions);
            const auto other = root.getChildFile ("Autre sortie");
            auto collide = LibraryBuilder::plan (*r, keepA, categories, other, { kits.getFullPathName() });
            juce::StringArray destinations;
            for (auto& item : collide.toCopy)
                destinations.add (item.destination);
            expect (destinations.contains ("Kick/Pack A/Kick A.wav") && destinations.contains ("Kick/Pack F/Kick A.wav"),
                    destinations.joinIntoString (", "));

            beginTest (juce::String::fromUTF8 ("Journal : annuler supprime exactement les fichiers copiés"));
            const auto data2 = root.getChildFile ("Data2");
            expect (LibraryBuilder::saveJournal (data2, { entry }));
            auto journal = LibraryBuilder::loadJournal (data2);
            expectEquals ((int) journal.size(), 1);
            expectEquals (journal[0].files.size(), 3);

            juce::String error;
            expect (LibraryBuilder::undo (journal[0], error), error);
            expect (journal[0].undone);
            expect (! out.exists(), juce::String::fromUTF8 ("le dossier vidé est retiré"));
            expectEquals (hashFolder (kits), before);
        }

        beginTest (juce::String::fromUTF8 ("Cache : enregistrement et relecture identiques"));
        expect (Library::saveCache (data, engine.getCache()));
        const auto reloaded = Library::loadCache (data);
        expectEquals ((int) reloaded.size(), 10);
        {
            ScanEngine fresh;
            fresh.setCache (reloaded);
            auto again = fresh.scan ({ kits.getFullPathName() }, 90.0f, {});
            expect (again != nullptr);
            if (again != nullptr)
            {
                expectEquals (again->added + again->updated, 0);   // rien n'est réanalysé
                expectEquals ((int) again->groups.size(), (int) r->groups.size());
            }
        }

        beginTest (juce::String::fromUTF8 ("Actualiser : seuls les changements sont relus"));
        expect (! engine.checkChanges ({ kits.getFullPathName() }, {}).any());
        expect (writeAudio (wav, kits.getChildFile ("Pack E/Other kick.wav"), makeKick (70.0f, 0.12f), rate, 16));
        expect (kits.getChildFile ("Pack F/broken.wav").deleteFile());
        expect (writeAudio (wav, kits.getChildFile ("Pack G/New.wav"), makeSnare(), rate, 24));

        const auto changes = engine.checkChanges ({ kits.getFullPathName() }, {});
        expectEquals (changes.added, 1);
        expectEquals (changes.modified, 1);
        expectEquals (changes.removed, 1);

        auto refreshed = engine.scan ({ kits.getFullPathName() }, 90.0f, {});
        expect (refreshed != nullptr);
        if (refreshed != nullptr)
        {
            expectEquals (refreshed->added, 1);
            expectEquals (refreshed->updated, 1);
            expectEquals (refreshed->removed, 1);
            expectEquals ((int) refreshed->sounds.size(), 10);
        }

        beginTest (juce::String::fromUTF8 ("Dossier introuvable : signalé, cache conservé"));
        auto missing = engine.scan ({ kits.getFullPathName(), root.getChildFile (juce::String::fromUTF8 ("Disque débranché")).getFullPathName() }, 90.0f, {});
        expect (missing != nullptr && missing->missingFolders.size() == 1);

        beginTest (juce::String::fromUTF8 ("Réglages : enregistrement et relecture"));
        Settings s;
        s.folders.add (kits.getFullPathName());
        s.threshold = 85.0f;
        s.decisions["x:abc"] = "both";
        expect (Library::saveSettings (data, s));
        const auto s2 = Library::loadSettings (data);
        expectEquals (s2.folders.size(), 1);
        expectEquals (s2.threshold, 85.0f);
        expectEquals (s2.decisions.at ("x:abc"), juce::String ("both"));

        root.deleteRecursively();
    }
};


//==============================================================================
class SortTests final : public juce::UnitTest
{
public:
    SortTests() : juce::UnitTest ("Tri", "dko") {}

    static SoundInfo named (const juce::String& path)
    {
        SoundInfo s;
        s.path = path;
        return s;
    }

    void runTest() override
    {
        Classifier c;
        const auto root = juce::File::getCurrentWorkingDirectory().getChildFile ("Kits").getFullPathName();
        const auto at = [&] (const char* rel) { return named (root + juce::File::getSeparatorString() + juce::String::fromUTF8 (rel).replaceCharacter ('/', juce::File::getSeparatorChar())); };

        beginTest (juce::String::fromUTF8 ("Catégories perso : création, mots-clés, renommage"));
        {
            juce::StringArray names;
            for (int i = 0; i < Category::count; ++i) names.add ({});
            names.set (Category::firstCustom, "Log drum");
            names.set (Category::kick, "Grosse caisse");
            Category::setCustomisation (names, {});
            expect (Category::isUsed (Category::firstCustom));
            expect (! Category::isUsed (Category::firstCustom + 1));
            expectEquals (Category::name (Category::kick), juce::String ("Grosse caisse"));
            expectEquals (Category::fromName ("Kick"), (int) Category::kick);           // nom d'origine
            expectEquals (Category::fromName ("Grosse caisse"), (int) Category::kick);  // nouveau nom
            expectEquals (Category::fromName ("Perso 1"), (int) Category::firstCustom); // clé enregistrée
            Classifier custom;
            custom.setCategoryKeywords (Classifier::defaultCategoryKeywords() + "\nLog drum: logdrum, log drum\n");
            expectEquals (custom.suggest (at ("Pack/Afro LogDrum 3.wav"), root).category, (int) Category::firstCustom);
            Category::setCustomisation ({}, {});
            expect (! Category::isUsed (Category::firstCustom));
        }

        beginTest (juce::String::fromUTF8 ("Découpage des noms"));
        expectEquals (Classifier::tokenise ("Big_KickHard02.wav").joinIntoString (" "), juce::String ("big kick hard 02 wav"));
        expectEquals (Classifier::tokenise ("OpenHH-3").joinIntoString (" "), juce::String ("open hh 3"));

        beginTest (juce::String::fromUTF8 ("Catégorie par le nom"));
        expectEquals (c.suggest (at ("Pack/BD_Punchy.wav"), root).category, (int) Category::kick);
        expectEquals (c.suggest (at ("Pack/Kicks 01.wav"), root).category, (int) Category::kick);
        expectEquals (c.suggest (at ("Pack/Snare Tight.wav"), root).category, (int) Category::snare);
        expectEquals (c.suggest (at ("Pack/Closed Hat 3.wav"), root).category, (int) Category::closedHat);
        expectEquals (c.suggest (at ("Pack/Open Hat 3.wav"), root).category, (int) Category::openHat);
        expectEquals (c.suggest (at ("Pack/OpenHH.wav"), root).category, (int) Category::openHat);
        expectEquals (c.suggest (at ("Pack/Crash.aif"), root).category, (int) Category::cymbal);
        expectEquals (c.suggest (at ("Pack/808 Long.wav"), root).category, (int) Category::bass808);
        expectEquals (c.suggest (at ("Pack/Shaker.wav"), root).category, (int) Category::perc);
        expectEquals (c.suggest (at ("Pack/Vox Hey.wav"), root).category, (int) Category::vocal);
        expect (c.suggest (at ("Pack/BD_Punchy.wav"), root).sure);

        beginTest (juce::String::fromUTF8 ("Catégorie par le dossier, ambiguïtés"));
        const auto inFolder = c.suggest (at ("Trap Kit/Snares/Thing 01.wav"), root);
        expectEquals (inFolder.category, (int) Category::snare);
        expect (inFolder.source == Suggestion::Source::folder);
        expect (! c.suggest (at ("Pack/Kick Clap Combo.wav"), root).sure, juce::String::fromUTF8 ("deux catégories : à vérifier"));
        expectEquals (c.suggest (at ("Pack/Thing.wav"), root).category, (int) Category::unsorted);

        beginTest (juce::String::fromUTF8 ("Mots-clés modifiés par l'utilisateur"));
        Classifier custom;
        custom.setCategoryKeywords ("Kick: boum\nInconnue: truc\n");
        expectEquals (custom.suggest (at ("Pack/Gros Boum.wav"), root).category, (int) Category::kick);
        expectEquals (custom.suggest (at ("Pack/Kick.wav"), root).category, (int) Category::unsorted);

        beginTest ("Genre par le dossier du kit");
        expectEquals (c.suggestGenre (at ("Dark Trap Kit Vol 2/Kicks/k.wav").path, root), juce::String ("Trap"));
        expectEquals (c.suggestGenre (at ("LoFi Dreams/Snare.wav").path, root), juce::String ("Lo-Fi"));
        expectEquals (c.suggestGenre (at ("Pack/Kick.wav").path, root), juce::String());

        beginTest (juce::String::fromUTF8 ("Catégorie par le son (à vérifier)"));
        const auto analyse = [] (const juce::AudioBuffer<float>& b)
        {
            SoundInfo s;
            s.readable = true;
            Fingerprint::analyseSamples (b.getReadPointer (0), b.getNumSamples(), rate, s);
            return s;
        };

        const auto kick = c.suggest (analyse (makeKick (50.0f, 0.15f)));
        expectEquals (kick.category, (int) Category::kick);
        expect (kick.source == Suggestion::Source::sound && ! kick.sure);
        expectEquals (c.suggest (analyse (makeSnare())).category, (int) Category::snare);
        const auto hat = analyse (makeHat());
        expectEquals (c.suggest (hat).category, (int) Category::closedHat);

        beginTest (juce::String::fromUTF8 ("Boucle ou son seul"));
        expect (Classifier::isLikelyLoop (at ("Pack/Drum Loop 01.wav")));
        expect (Classifier::isLikelyLoop (at ("Pack/Groove_120bpm.wav")));
        expect (Classifier::isLikelyLoop (at ("Pack/Loops/Funky.wav")));
        expect (! Classifier::isLikelyLoop (at ("Pack/Loops/One Shots/Kick.wav")));
        expect (! Classifier::isLikelyLoop (analyse (makeKick (50.0f, 0.15f))));

        // 3 s de coups de charley tous les 250 ms : boucle.
        juce::AudioBuffer<float> pattern (1, (int) (rate * 3.0));
        pattern.clear();
        const auto oneHat = makeHat();
        for (int k = 0; k < 12; ++k)
        {
            const auto at250 = (int) (rate * 0.25 * k);
            pattern.copyFrom (0, at250, oneHat, 0, 0, juce::jmin (oneHat.getNumSamples(), pattern.getNumSamples() - at250));
        }
        expect (Classifier::isLikelyLoop (analyse (pattern)));
    }
};


//==============================================================================
class MapTests final : public juce::UnitTest
{
public:
    MapTests() : juce::UnitTest (juce::String::fromUTF8 ("Carte des sons"), "dko") {}

    static SoundInfo analyse (const juce::AudioBuffer<float>& b)
    {
        SoundInfo s;
        s.readable = true;
        Fingerprint::analyseSamples (b.getReadPointer (0), b.getNumSamples(), rate, s);
        return s;
    }

    // Snare variée : bruit plus ou moins long, ton plus ou moins grave.
    static juce::AudioBuffer<float> snareVariant (int seed, float decay, double toneHz)
    {
        const auto length = (int) (rate * 0.4);
        juce::AudioBuffer<float> b (1, length);
        juce::Random random (seed);
        for (int i = 0; i < length; ++i)
        {
            const auto t = i / rate;
            b.setSample (0, i, (float) ((0.6 * (random.nextFloat() * 2.0f - 1.0f) + 0.4 * std::sin (juce::MathConstants<double>::twoPi * toneHz * t))
                                        * std::exp (-t / decay)) * 0.8f);
        }
        return b;
    }

    static juce::AudioBuffer<float> hatVariant (int seed, float decay)
    {
        const auto length = (int) (rate * 0.3);
        juce::AudioBuffer<float> b (1, length);
        juce::Random random (seed);
        float previous = 0.0f;
        for (int i = 0; i < length; ++i)
        {
            const auto noise = random.nextFloat() * 2.0f - 1.0f;
            b.setSample (0, i, (float) ((noise - previous) * 0.5 * std::exp (-(i / rate) / decay)));
            previous = noise;
        }
        return b;
    }

    void runTest() override
    {
        // 3 familles de 12 sons : kicks, snares, hi-hats, avec des variations.
        std::vector<SoundInfo> sounds;
        std::vector<int> family;
        for (int i = 0; i < 12; ++i)
        {
            sounds.push_back (analyse (makeKick (42.0f + 2.0f * i, 0.10f + 0.02f * (float) (i % 5))));        family.push_back (0);
            sounds.push_back (analyse (snareVariant (100 + i, 0.05f + 0.01f * (float) (i % 4), 170.0 + 8.0 * i))); family.push_back (1);
            sounds.push_back (analyse (hatVariant (200 + i, 0.015f + 0.004f * (float) (i % 4))));             family.push_back (2);
        }
        sounds.push_back (SoundInfo{});   // son illisible : pas de portrait
        family.push_back (-1);

        std::vector<std::vector<float>> portraits;
        for (auto& s : sounds)
            portraits.push_back (SoundMap::describe (s));

        beginTest (juce::String::fromUTF8 ("Portraits"));
        expectEquals ((int) portraits[0].size(), SoundMap::descriptorSize);
        expect (portraits.back().empty());

        beginTest (juce::String::fromUTF8 ("Même son à −6 dB : presque identique"));
        {
            auto quiet = makeKick (50.0f, 0.18f);
            quiet.applyGain (0.5f);
            const auto a = SoundMap::describe (analyse (makeKick (50.0f, 0.18f)));
            const auto b = SoundMap::describe (analyse (quiet));
            const auto pct = SoundMap::closeness (SoundMap::distance (a, b));
            logMessage ("  ressemblance kick / kick -6 dB : " + juce::String (pct, 1) + " %");
            expectGreaterThan (pct, 90.0f);
        }

        beginTest (juce::String::fromUTF8 ("Sons similaires : la même famille d'abord"));
        int correct = 0, total = 0;
        for (int t = 0; t < 36; ++t)
        {
            const auto near = SoundMap::nearest (portraits, t, 5);
            expectEquals ((int) near.size(), 5);
            for (auto& nb : near)
            {
                expect (nb.index != t && family[(size_t) nb.index] >= 0);
                correct += family[(size_t) nb.index] == family[(size_t) t] ? 1 : 0;
                ++total;
            }
            for (size_t j = 1; j < near.size(); ++j)
                expect (near[j].percent <= near[j - 1].percent);
        }
        logMessage ("  voisins de la même famille : " + juce::String (correct) + " / " + juce::String (total));
        expectGreaterOrEqual (correct, total * 9 / 10);

        {
            const auto kickVsHat = SoundMap::closeness (SoundMap::distance (portraits[0], portraits[2]));
            const auto kickVsKick = SoundMap::closeness (SoundMap::distance (portraits[0], portraits[3]));
            logMessage ("  kick/kick : " + juce::String (kickVsKick, 1) + " %, kick/hat : " + juce::String (kickVsHat, 1) + " %");
            expectGreaterThan (kickVsKick, kickVsHat + 20.0f);
        }

        beginTest (juce::String::fromUTF8 ("Carte : points dans le cadre, familles regroupées"));
        const auto map = SoundMap::layout (portraits);
        expectEquals ((int) map.size(), (int) sounds.size());
        expect (! map.back().placed);

        for (int i = 0; i < 36; ++i)
        {
            expect (map[(size_t) i].placed);
            expect (map[(size_t) i].x >= 0.0f && map[(size_t) i].x <= 1.0f && map[(size_t) i].y >= 0.0f && map[(size_t) i].y <= 1.0f);
        }

        // Pour chaque son, son plus proche voisin sur la carte est de la même famille.
        int sameOnMap = 0;
        for (int i = 0; i < 36; ++i)
        {
            int best = -1;
            float bestD = 1e9f;
            for (int j = 0; j < 36; ++j)
            {
                if (j == i) continue;
                const auto d = std::hypot (map[(size_t) i].x - map[(size_t) j].x, map[(size_t) i].y - map[(size_t) j].y);
                if (d < bestD) { bestD = d; best = j; }
            }
            sameOnMap += family[(size_t) best] == family[(size_t) i] ? 1 : 0;
        }
        logMessage ("  voisin le plus proche sur la carte, même famille : " + juce::String (sameOnMap) + " / 36");
        expectGreaterOrEqual (sameOnMap, 32);

        beginTest (juce::String::fromUTF8 ("Carte : toujours la même, et pas de points superposés"));
        const auto again = SoundMap::layout (portraits);
        bool same = true;
        for (size_t i = 0; i < map.size(); ++i)
            same = same && map[i].x == again[i].x && map[i].y == again[i].y;
        expect (same);

        {
            std::vector<std::vector<float>> twins (5, portraits[0]);
            const auto t = SoundMap::layout (twins);
            float minD = 1.0f;
            for (int i = 0; i < 5; ++i)
                for (int j = i + 1; j < 5; ++j)
                    minD = juce::jmin (minD, std::hypot (t[(size_t) i].x - t[(size_t) j].x, t[(size_t) i].y - t[(size_t) j].y));
            expectGreaterThan (minD, 0.02f);
        }

        beginTest (juce::String::fromUTF8 ("Carte : cas limites et abandon"));
        expect (SoundMap::layout ({}).empty());
        const auto one = SoundMap::layout ({ portraits[0] });
        expect (one.size() == 1 && one[0].placed);
        expect (SoundMap::layout (portraits, [] { return true; }).empty());

        beginTest (juce::String::fromUTF8 ("Carte : 3 000 sons en un temps raisonnable"));
        {
            std::vector<std::vector<float>> many;
            for (int i = 0; i < 3000; ++i)
            {
                auto p = portraits[(size_t) (i % 36)];
                for (size_t a = 0; a < p.size(); ++a)
                    p[a] += 0.05f * (float) std::sin (i * 0.37 + a);
                many.push_back (std::move (p));
            }
            const auto start = juce::Time::getMillisecondCounterHiRes();
            const auto big = SoundMap::layout (many);
            const auto seconds = (juce::Time::getMillisecondCounterHiRes() - start) / 1000.0;
            logMessage ("  3 000 sons placés en " + juce::String (seconds, 2) + " s");
            expectEquals ((int) big.size(), 3000);
            expectLessThan (seconds, 30.0);

            // 3.0 : pas de zone vide. Chaque case d'une grille 8 × 8 dont le centre tombe dans
            // le disque de la carte contient au moins un son.
            std::array<int, 64> cells {};
            float cx = 0.0f, cy = 0.0f;
            for (auto& p : big) { cx += p.x / 3000.0f; cy += p.y / 3000.0f; }
            float radius = 0.0f;
            for (auto& p : big) radius = juce::jmax (radius, std::hypot (p.x - cx, p.y - cy));
            for (auto& p : big)
                ++cells[(size_t) (juce::jlimit (0, 7, (int) ((p.x - cx + radius) / (2.0f * radius) * 8.0f)) * 8
                                  + juce::jlimit (0, 7, (int) ((p.y - cy + radius) / (2.0f * radius) * 8.0f)))];
            int empty = 0;
            for (int i = 0; i < 64; ++i)
            {
                const auto ux = ((float) (i / 8) + 0.5f) / 8.0f * 2.0f - 1.0f, uy = ((float) (i % 8) + 0.5f) / 8.0f * 2.0f - 1.0f;
                if (std::hypot (ux, uy) < 0.8f && cells[(size_t) i] == 0)
                    ++empty;
            }
            expectEquals (empty, 0);
        }
    }
};

// Le script d'installation de la mise à jour : chemins bien protégés, version affichée.
struct UpdateScriptTests final : public juce::UnitTest
{
    UpdateScriptTests() : juce::UnitTest (juce::String::fromUTF8 ("Script de mise à jour"), "dko") {}

    void runTest() override
    {
        beginTest (juce::String::fromUTF8 ("Windows : chemins entre apostrophes, apostrophe doublée"));
        const juce::File zip (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Twinless-v2.8.0-Windows.zip"));
        const juce::StringArray targets { "C:/Program Files/Common Files/VST3/Twinless.vst3", "D:/Yann's plugins/Twinless.vst3" };
        const juce::StringArray legacy { "C:/Program Files/Common Files/VST3/Drumkit Organizer.vst3" };
        const auto win = SelfUpdate::makeWindowsScript (zip, "1.0.0", targets, legacy);
        expect (win.contains ("'C:/Program Files/Common Files/VST3/Twinless.vst3'"));
        expect (win.contains ("'D:/Yann''s plugins/Twinless.vst3'"));
        expect (win.contains ("$legacy = @('C:/Program Files/Common Files/VST3/Drumkit Organizer.vst3')"));
        expect (win.contains ("version 1.0.0"));
        expect (win.contains ("Read-Host"));

        beginTest (juce::String::fromUTF8 ("Mac : chemins entre apostrophes, apostrophe protégée"));
        const juce::StringArray macTargets { "/Users/yann/Library/Audio/Plug-Ins/VST3/Twinless.vst3", "/Users/o'neil/Twinless.component" };
        const auto mac = SelfUpdate::makeMacScript (zip, "1.0.0", macTargets, { "/Users/yann/Library/Audio/Plug-Ins/VST3/Drumkit Organizer.vst3" });
        expect (mac.startsWith ("#!/bin/bash"));
        expect (mac.contains ("'/Users/yann/Library/Audio/Plug-Ins/VST3/Twinless.vst3'"));
        expect (mac.contains ("'/Users/o'\\''neil/Twinless.component'"));
        expect (mac.contains ("LEGACY=('/Users/yann/Library/Audio/Plug-Ins/VST3/Drumkit Organizer.vst3')"));
        expect (! mac.contains ("\r"));

        beginTest ("Cibles : jamais vides sur Mac et Windows, sans doublon");
        const auto t = SelfUpdate::installTargets();
       #if JUCE_WINDOWS || JUCE_MAC
        expect (t.size() >= 1);
       #endif
        for (int i = 0; i < t.size(); ++i)
            expectEquals (t.indexOf (t[i], true), i);
    }
};

// Séquenceur (2.8) : kit, patterns, ordre de lecture, sauvegarde, export MIDI, moteur audio.
struct KitTests final : public juce::UnitTest
{
    KitTests() : juce::UnitTest (juce::String::fromUTF8 ("Kit et séquenceur"), "dko") {}

    static std::shared_ptr<SampleData> click()
    {
        auto d = std::make_shared<SampleData>();
        d->rate = 44100.0;
        d->forward.setSize (1, 4410);
        for (int i = 0; i < 4410; ++i)
            d->forward.setSample (0, i, 0.8f * std::exp (-(float) i / 400.0f));
        d->reversed.makeCopyOf (d->forward);
        return d;
    }

    static float renderPeak (SequencerEngine& engine, int samples, bool hostPlaying = false)
    {
        juce::AudioBuffer<float> out (2, samples);
        out.clear();
        SequencerEngine::Outputs o;
        o.main = &out;
        juce::AudioBuffer<float> s1 (2, samples), s2 (2, samples);
        s1.clear(); s2.clear();
        o.sends[0] = &s1; o.sends[1] = &s2;
        SequencerEngine::Host host;
        host.playing = hostPlaying;
        host.bpm = 120.0;
        juce::MidiBuffer midi;
        for (int done = 0; done < samples; done += 512)
        {
            juce::AudioBuffer<float> part (out.getArrayOfWritePointers(), 2, done, juce::jmin (512, samples - done));
            juce::AudioBuffer<float> p1 (s1.getArrayOfWritePointers(), 2, done, part.getNumSamples()), p2 (s2.getArrayOfWritePointers(), 2, done, part.getNumSamples());
            o.main = &part; o.sends[0] = &p1; o.sends[1] = &p2;
            host.ppq = done / 44100.0 * 2.0;
            engine.render (o, part.getNumSamples(), host, midi);
        }
        return out.getMagnitude (0, samples);
    }

    void runTest() override
    {
        beginTest (juce::String::fromUTF8 ("Kit de départ : 8 pistes, notes C3.., pattern A de 16 cases"));
        auto k = Kit::makeDefault();
        expectEquals ((int) k.tracks.size(), 8);
        expectEquals (k.tracks[0].note, 60);
        expectEquals (k.tracks[7].note, 67);
        expectEquals (k.tracks[7].voices, 1);   // 808 : Mono
        expectEquals ((int) k.patterns.size(), 1);
        expectEquals (k.patterns[0].length, 16);
        expectEquals (k.tracks[4].choke, 1);

        beginTest ("Noms des patterns et initiales");
        expectEquals (Kit::patternName (0), juce::String ("A"));
        expectEquals (Kit::patternName (25), juce::String ("Z"));
        expectEquals (Kit::patternName (26), juce::String ("AA"));
        expectEquals (Kit::initials ("Kick 2"), juce::String ("K2"));
        expectEquals (Kit::initials (juce::String::fromUTF8 ("HH fermé")), juce::String ("HF"));
        expectEquals (Kit::initials ("Snare"), juce::String ("SN"));
        expectEquals (Kit::initials ("808"), juce::String ("808"));

        beginTest (juce::String::fromUTF8 ("Patterns sans limite, ordre de lecture libre"));
        const auto b = k.addPattern();
        const auto c = k.addPattern (0);
        expectEquals ((int) k.patterns.size(), 3);
        k.patterns[(size_t) b].length = 8;
        k.chain = { 0, 0, b, c };
        expectEquals (k.totalSteps(), 16 + 16 + 8 + 16);
        auto pos = k.locate (16 + 16 + 3);
        expectEquals (pos.pattern, b);
        expectEquals (pos.step, 3);
        expectEquals (pos.chainIndex, 2);
        pos = k.locate (56 + 1);   // un tour complet plus tard
        expectEquals (pos.pattern, 0);
        expectEquals (pos.step, 1);
        pos = k.locate (-1);
        expectEquals (pos.pattern, c);
        expectEquals (pos.step, 15);

        k.removePattern (b);
        expectEquals ((int) k.patterns.size(), 2);
        expect (k.chain == std::vector<int> { 0, 0, 1 });
        for (auto& t : k.tracks)
            expectEquals ((int) t.steps.size(), 2);

        beginTest (juce::String::fromUTF8 ("Pistes : ajout, déplacement, suppression"));
        k.addTrack ("Rim");
        expectEquals ((int) k.tracks.size(), 9);
        expectEquals ((int) k.tracks.back().steps.size(), 2);
        const auto id = k.tracks[0].id;
        k.moveTrack (0, 3);
        expectEquals (k.tracks[3].id, id);
        expectEquals (k.indexOfTrack (id), 3);
        k.removeTrack (3);
        expectEquals (k.indexOfTrack (id), -1);

        beginTest ("Sauvegarde : tout revient identique");
        k.tracks[0].steps[0][4] = 0.5f;
        k.tracks[1].pitch = -7.0f;
        k.tracks[2].reverse = true;
        k.tracks[1].accent[3] = 0.25f;
        k.tracks[1].accentAmount = 0.8f;
        k.tracks[1].accentOn = false;
        k.tracks[2].filterType = filterDfm;
        k.tracks[2].drive = 0.4f;
        k.tracks[2].voices = 2;
        k.fx[1].path = "C:/VST3/Reverb.vst3";
        k.name = juce::String::fromUTF8 ("Trap Night é");
        Kit back;
        expect (Kit::fromXml (k.toXml(), back));
        expectEquals (back.name, k.name);
        expectEquals ((int) back.tracks.size(), (int) k.tracks.size());
        expectWithinAbsoluteError (back.tracks[0].steps[0][4], 0.5f, 0.01f);
        expectWithinAbsoluteError (back.tracks[1].pitch, -7.0f, 0.001f);
        expect (back.tracks[2].reverse);
        expectWithinAbsoluteError (back.tracks[1].accent[3], 0.25f, 0.01f);
        expectWithinAbsoluteError (back.tracks[1].accentAmount, 0.8f, 0.01f);
        expect (! back.tracks[1].accentOn);
        expectEquals (back.tracks[2].filterType, (int) filterDfm);
        expectWithinAbsoluteError (back.tracks[2].drive, 0.4f, 0.001f);
        expectEquals (back.tracks[2].voices, 2);

        beginTest (juce::String::fromUTF8 ("Ancienne sauvegarde : la courbe d'accentuation du kit va à chaque piste"));
        {
            auto tree = Kit::makeDefault().toTree();
            tree.setProperty ("accent", "1 0.5 1 0.5", nullptr);
            tree.setProperty ("accentAmount", 0.7f, nullptr);
            for (auto tr : tree.getChildWithName ("Tracks"))
                tr.removeProperty ("accent", nullptr);
            const auto old = Kit::fromTree (tree);
            expectWithinAbsoluteError (old.tracks[3].accent[1], 0.5f, 0.01f);
            expectWithinAbsoluteError (old.tracks[3].accentAmount, 0.7f, 0.01f);
        }
        expect (back.chain == k.chain);
        expectEquals (back.fx[1].path, k.fx[1].path);
        expectEquals (back.nextId, k.nextId);
        expect (! Kit::fromXml ("<autre/>", back));

        beginTest ("Export MIDI : une piste, notes au bon endroit");
        Kit m = Kit::makeDefault();
        for (int s : { 0, 4, 8, 12 })
            m.tracks[0].steps[0][(size_t) s] = 1.0f;
        m.tracks[2].steps[0][4] = 0.5f;
        const auto seq = m.toMidi (0);
        int ons = 0;
        for (int i = 0; i < seq.getNumEvents(); ++i)
            if (seq.getEventPointer (i)->message.isNoteOn())
            {
                expectEquals (seq.getEventPointer (i)->message.getNoteNumber(), 60);   // une piste = Simpler, Do 3
                expectWithinAbsoluteError (seq.getEventPointer (i)->message.getTimeStamp(), (double) (ons * 4 * 240), 0.001);
                ++ons;
            }
        expectEquals (ons, 4);
        expectEquals (m.toMidi (-1).getNumEvents(), 10);   // tout le kit : 5 notes (on + off)

        juce::MidiFile file;
        const auto data = m.toMidiFile (0);
        juce::MemoryInputStream in (data, false);
        expect (file.readFrom (in));
        expectEquals (file.getNumTracks(), 1);

        beginTest (juce::String::fromUTF8 ("Roulements et hauteur par pas : export MIDI"));
        m.tracks[0].setRoll (0, 4, 3);
        m.tracks[0].setTune (0, 8, -5);
        {
            const auto s2 = m.toMidi (0);
            int count = 0, low = 0;
            for (int i = 0; i < s2.getNumEvents(); ++i)
                if (s2.getEventPointer (i)->message.isNoteOn())
                {
                    ++count;
                    if (s2.getEventPointer (i)->message.getNoteNumber() == 55) ++low;
                }
            expectEquals (count, 6);   // 4 cases, dont une jouée 3 fois
            expectEquals (low, 1);
        }

        beginTest (juce::String::fromUTF8 ("Nouveau pattern = copie du pattern A"));
        {
            const auto nb = m.addPattern();
            expectWithinAbsoluteError (m.tracks[0].stepAt (nb, 4), 1.0f, 0.001f);
            expectEquals (m.tracks[0].rollAt (nb, 4), 3);
            m.tracks[0].steps[(size_t) nb][4] = 0.0f;
            expectWithinAbsoluteError (m.tracks[0].stepAt (0, 4), 1.0f, 0.001f);   // le A ne bouge pas
            m.removePattern (nb);
        }

        beginTest ("Grooves : types, import .agr, sauvegarde");
        {
            Track t;
            t.swing = 1.0f;
            t.groove = 0;
            expectWithinAbsoluteError (m.timingOf (t, 1, 120.0).offset, 0.5, 0.001);
            expectWithinAbsoluteError (m.timingOf (t, 2, 120.0).offset, 0.0, 0.001);
            t.groove = 4;
            expectWithinAbsoluteError (m.timingOf (t, 2, 120.0).offset, 0.4, 0.001);
            for (int g = 0; g < Kit::numBuiltInGrooves; ++g)
                expect (Kit::builtInGrooveName (g).isNotEmpty());

            const juce::String agr = "<Ableton><Groove><Clip><Value><MidiClip><Notes><KeyTracks><KeyTrack><Notes>"
                                     "<MidiNoteEvent Time=\"0\" Duration=\"0.1\" Velocity=\"127\"/>"
                                     "<MidiNoteEvent Time=\"0.3\" Duration=\"0.1\" Velocity=\"64\"/>"
                                     "</Notes></KeyTrack></KeyTracks></Notes></MidiClip></Value></Clip></Groove></Ableton>";
            Groove g;
            expect (Groove::fromAgrText (agr, "MPC 16 Swing-62", g));
            expectWithinAbsoluteError (g.timing[1], 0.2f, 0.001f);
            expectWithinAbsoluteError (g.velocity[1], 64.0f / 127.0f, 0.01f);
            const auto type = m.importGroove (g);
            expectEquals (type, 100);
            m.tracks[3].groove = type;
            m.tracks[3].grooveName = g.name;
            m.tracks[3].edit.loop = true;
            m.tracks[3].edit.start = 0.1f;
            m.tracks[3].edit.gain = -6.0f;
            m.accentOn = false;
            Kit back;
            expect (Kit::fromXml (m.toXml(), back));
            expectEquals (back.tracks[3].groove, 100);
            expectEquals ((int) back.grooves.size(), 1);
            expectWithinAbsoluteError (back.grooves[0].timing[1], 0.2f, 0.01f);
            expect (back.tracks[3].edit.loop);
            expectWithinAbsoluteError (back.tracks[3].edit.start, 0.1f, 0.001f);
            expectWithinAbsoluteError (back.tracks[3].edit.gain, -6.0f, 0.001f);
            expectEquals (back.tracks[0].rollAt (0, 4), 3);
            expectEquals (back.tracks[0].tuneAt (0, 8), -5);
            expect (! back.accentOn);
            expect (! Groove::fromAgrText ("<Ableton/>", "x", g));
            m.accentOn = true;
        }

        beginTest (juce::String::fromUTF8 ("Accordeur, Snap, silence du début"));
        {
            std::vector<float> sine (8192);
            for (size_t i = 0; i < sine.size(); ++i)
                sine[i] = 0.8f * (float) std::sin (juce::MathConstants<double>::twoPi * 110.0 * (double) i / 44100.0);
            const auto f = dko::sampletools::detectPitch (sine.data(), (int) sine.size(), 44100.0);
            expectWithinAbsoluteError (f, 110.0, 1.0);
            int note = 0;
            const auto cents = dko::sampletools::centsFromNearest (f, 440.0, note);
            expectEquals (note, 45);
            expect (std::abs (cents) < 15.0);
            expect (dko::sampletools::noteName (69).startsWith ("La 4"));

            const auto z = dko::sampletools::nearestZeroCrossing (sine.data(), (int) sine.size(), 100);
            expect (std::abs (sine[(size_t) z]) < 0.02f);

            std::vector<float> late (1000, 0.0f);
            late[400] = 0.5f;
            expectEquals (dko::sampletools::firstSoundSample (late.data(), 1000), 400);

            juce::Random rnd (3);
            std::vector<float> noise (8192);
            for (auto& v : noise) v = rnd.nextFloat() * 2.0f - 1.0f;
            expectEquals (dko::sampletools::detectPitch (noise.data(), (int) noise.size(), 44100.0), 0.0);
        }

        beginTest (juce::String::fromUTF8 ("Accentuation : formes de départ, une courbe par piste"));
        Kit::applyAccentShape (m.tracks[0], 3, 4);
        expectWithinAbsoluteError (m.tracks[0].accent[0], 0.0f, 0.001f);
        expectWithinAbsoluteError (m.tracks[0].accent[3], 1.0f, 0.001f);
        m.tracks[0].accentAmount = 1.0f;
        expectWithinAbsoluteError (m.accentAt (m.tracks[0], 0), 0.0f, 0.001f);
        expectWithinAbsoluteError (m.accentAt (m.tracks[1], 0), 1.0f, 0.001f);   // autre piste : sa propre courbe
        m.tracks[0].accentOn = false;
        expectWithinAbsoluteError (m.accentAt (m.tracks[0], 0), 1.0f, 0.001f);   // case de la piste décochée
        m.tracks[0].accentOn = true;
        Kit::applyAccentShape (m.tracks[0], 3, 2);                                 // 1/8 : la forme se répète plus vite
        expectWithinAbsoluteError (m.tracks[0].accent[1], 1.0f, 0.001f);
        expectWithinAbsoluteError (m.tracks[0].accent[2], 0.0f, 0.001f);
        m.tracks[0].accentAmount = 0.0f;
        expectWithinAbsoluteError (m.accentAt (m.tracks[0], 0), 1.0f, 0.001f);

        beginTest (juce::String::fromUTF8 ("Lecture : pattern seul, ou ordre de lecture depuis un pattern"));
        {
            Kit c = Kit::makeDefault();
            c.addPattern (0);
            c.addPattern (0);
            c.chain = { 0, 1, 2 };
            c.editPattern = 2;
            expectEquals (c.locate (0).pattern, 0);
            c.soloPattern = true;                      // pattern C seul, malgré l'ordre de lecture
            expectEquals (c.locate (0).pattern, 2);
            expectEquals (c.locate (17).pattern, 2);
            c.soloPattern = false;
            c.chainStart = 2;                          // l'ordre de lecture repart de C
            expectEquals (c.locate (0).pattern, 2);
            expectEquals (c.locate (16).pattern, 0);
            expectEquals (c.locate (16).chainIndex, 0);
            expectEquals (c.totalSteps(), 48);
        }

        beginTest (juce::String::fromUTF8 ("Grille ternaire : longueur, coups replacés, lecture et export"));
        {
            Kit c = Kit::makeDefault();
            auto& st = c.tracks[0].steps[0];
            for (int i : { 0, 4, 8, 12 })
                st[(size_t) i] = 1.0f;                 // un coup par temps
            c.tracks[0].setTune (0, 4, 5);
            c.setTriplet (0, true);
            expectEquals (c.patterns[0].length, 12);
            for (int i : { 0, 3, 6, 9 })
                expectEquals (c.tracks[0].stepAt (0, i), 1.0f);
            expectEquals (c.tracks[0].tuneAt (0, 3), 5);
            expectEquals ((int) c.totalTicks(), 48);   // une mesure, comme en binaire
            const auto pos = c.locateTick (13);
            expectEquals (pos.step, 3);
            expectEquals (pos.tickInStep, 1);
            expectEquals (pos.stepTicks, 4);

            // Ordre A (binaire) puis B (ternaire) : B commence après les 48 tics de A.
            Kit d = Kit::makeDefault();
            d.addPattern (0);
            d.setTriplet (1, true);
            d.chain = { 0, 1 };
            expectEquals (d.locateTick (47).pattern, 0);
            expectEquals (d.locateTick (48).pattern, 1);
            expectEquals (d.locateTick (52).step, 1);

            // Export MIDI : un coup ternaire tous les 1/3 de temps (320 tics MIDI).
            Kit e = Kit::makeDefault();
            e.setTriplet (0, true);
            e.tracks[0].steps[0][0] = e.tracks[0].steps[0][1] = 1.0f;
            const auto seq = e.toMidi (0);
            juce::Array<double> ons;
            for (int i = 0; i < seq.getNumEvents(); ++i)
                if (seq.getEventPointer (i)->message.isNoteOn())
                    ons.add (seq.getEventPointer (i)->message.getTimeStamp());
            expectEquals (ons.size(), 2);
            expectWithinAbsoluteError (ons[1] - ons[0], 320.0, 0.5);

            c.setTriplet (0, false);
            expectEquals (c.patterns[0].length, 16);
            expectEquals (c.tracks[0].stepAt (0, 12), 1.0f);
        }

        beginTest (juce::String::fromUTF8 ("Sons empilés : enregistrement et relecture, voix à 1 par défaut"));
        {
            Kit c = Kit::makeDefault();
            expectEquals (c.tracks[0].voices, 1);
            Track::Layer l;
            l.sample = "/tmp/couche.wav";
            l.category = 13;
            l.level = 0.5f;
            l.pan = -0.4f;
            l.pitch = 7.0f;
            l.start = 0.1f;
            l.mute = true;
            c.tracks[1].layers.push_back (l);
            c.patterns[0].triplet = true;
            const auto back = Kit::fromTree (c.toTree());
            expectEquals ((int) back.tracks[1].layers.size(), 1);
            const auto& b = back.tracks[1].layers[0];
            expectEquals (b.sample, l.sample);
            expectEquals (b.category, 13);
            expectWithinAbsoluteError (b.level, 0.5f, 0.001f);
            expectWithinAbsoluteError (b.pan, -0.4f, 0.001f);
            expectWithinAbsoluteError (b.pitch, 7.0f, 0.001f);
            expectWithinAbsoluteError (b.start, 0.1f, 0.001f);
            expect (b.mute);
            expect (back.patterns[0].triplet);
        }

        beginTest ("Moteur : joue les cases, muet, groupes de coupure");
        SequencerEngine engine;
        engine.prepare (44100.0);
        auto snap = std::make_shared<EngineSnapshot>();
        snap->kit = Kit::makeDefault();
        snap->kit.sync = false;
        snap->kit.tempo = 120.0;
        snap->kit.tracks[0].steps[0][0] = 1.0f;
        snap->kit.tracks[0].steps[0][8] = 1.0f;
        const auto sample = click();
        snap->samples.assign (snap->kit.tracks.size(), nullptr);
        snap->samples[0] = sample;
        engine.setSnapshot (snap);

        expectWithinAbsoluteError (renderPeak (engine, 22050), 0.0f, 1.0e-6f);   // à l'arrêt : silence
        engine.setInternalPlaying (true);
        expectGreaterThan (renderPeak (engine, 44100), 0.3f);
        expect (engine.isRunning());

        auto muted = std::make_shared<EngineSnapshot> (*snap);
        muted->kit.tracks[0].mute = true;
        engine.setSnapshot (muted);
        engine.setInternalPlaying (false);
        engine.setInternalPlaying (true);
        renderPeak (engine, 1024);                 // Muet : le son s'éteint en micro-fondu
        expectWithinAbsoluteError (renderPeak (engine, 44100), 0.0f, 1.0e-6f);

        engine.setSnapshot (snap);
        engine.trigger (0, 1.0f);   // écoute depuis l'interface, même à l'arrêt
        engine.setInternalPlaying (false);
        expectGreaterThan (renderPeak (engine, 2048), 0.3f);

        beginTest (juce::String::fromUTF8 ("Données : l'ancien dossier DrumkitOrganizer est repris une fois"));
        const auto base = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("twinless-migration-test");
        base.deleteRecursively();
        const auto oldDir = base.getChildFile ("DrumkitOrganizer"), newDir = base.getChildFile ("Twinless");
        oldDir.getChildFile ("settings.json").create();
        oldDir.getChildFile ("settings.json").replaceWithText ("{}");
        expect (Library::migrateDataFolder (oldDir, newDir));
        expect (newDir.getChildFile ("settings.json").existsAsFile());
        expect (! Library::migrateDataFolder (oldDir, newDir));   // déjà fait
        expect (oldDir.getChildFile ("settings.json").existsAsFile());
        base.deleteRecursively();
    }
};


// Mutation (3.1.1) : synthé de batterie, mesure d'un son, variantes calibrées à l'oreille.
struct MutationTests final : public juce::UnitTest
{
    MutationTests() : juce::UnitTest ("Mutation", "dko") {}

    void runTest() override
    {
        using namespace dko::synth;

        beginTest ("ADN : sauvegarde et relecture");
        {
            auto d = Dna::defaults (Family::snare);
            d.set (noiseFreq, 5123.0f);
            Dna back;
            expect (Dna::fromString (d.toString(), back));
            expect (back.family == Family::snare);
            expectWithinAbsoluteError (back.get (noiseFreq), 5123.0f, 0.5f);
            expect (! Dna::fromString ("n'importe quoi", back));
        }

        beginTest ("Rendu : son non vide, sans depassement");
        for (auto f : { Family::kick, Family::snare, Family::clap, Family::hat, Family::bass808, Family::tom, Family::perc })
        {
            const auto a = render (Dna::defaults (f));
            expect (a.getNumSamples() > 1000);
            expect (a.getMagnitude (0, a.getNumSamples()) <= 0.97f);
            expect (a.getRMSLevel (0, 0, juce::jmin (a.getNumSamples(), 4000)) > 0.01f, familyName (f));
        }

        beginTest ("Mesure : la graine refaite garde la note d'une 808");
        {
            auto src = Dna::defaults (Family::bass808);
            src.set (note, 62.0f);
            src.set (drive, 0.6f);
            const auto audio = render (src);
            const auto seed = measure (audio, renderRate, Family::bass808);
            expectWithinAbsoluteError (seed.get (note), 62.0f, 3.0f);
            const auto before = distance (portrait (render (Dna::defaults (Family::bass808)), renderRate), portrait (audio, renderRate));
            const auto after = distance (portrait (render (seed), renderRate), portrait (audio, renderRate));
            expect (after < before, "la mesure rapproche le son cree de l'original");
            logMessage ("808 : ecart avant " + juce::String (before, 2) + ", apres " + juce::String (after, 2));
        }

        beginTest ("Variantes : ecart entendu selon l'intensite, cadenas, reproductible");
        for (auto f : { Family::bass808, Family::snare })
        {
            const auto seed = Dna::defaults (f);
            const auto origin = portrait (render (seed), renderRate);
            std::array<bool, numParams> locked {};
            locked[(size_t) bodyDecay] = true;
            float previous = 0.0f;
            for (auto intensity : { 2, 5, 9 })
            {
                const auto vars = mutate (seed, intensity, 6, locked, 1);
                expect ((int) vars.size() == 6);
                float mean = 0.0f;
                for (auto& v : vars)
                {
                    mean += distance (portrait (render (v), renderRate), origin) / 6.0f;
                    expectEquals (v.get (bodyDecay), seed.get (bodyDecay));           // verrouille
                    expectEquals (v.get (glide), seed.get (glide));                   // glissement fixe
                    expectEquals (v.get (glideTime), seed.get (glideTime));
                    if (f == Family::bass808)
                        expectEquals (v.get (note), seed.get (note));                 // la note d'une 808 ne bouge pas
                }
                logMessage (familyName (f) + " intensite " + juce::String (intensity) + " : ecart moyen " + juce::String (mean, 2)
                            + " (vise " + juce::String (targetDistance (intensity), 2) + ")");
                expect (mean > previous, "l'ecart grandit avec l'intensite");
                expect (std::abs (mean - targetDistance (intensity)) < targetDistance (intensity) * 0.45f, "ecart proche de la cible");
                previous = mean;
            }
            const auto a = mutate (seed, 5, 3, locked, 7), b = mutate (seed, 5, 3, locked, 7);
            for (size_t i = 0; i < a.size(); ++i)
                expect (a[i].toString() == b[i].toString(), "mêmes variantes a la reouverture");
        }

        beginTest ("Enveloppe de hauteur");
        {
            dko::Track::PitchEnv pe;
            pe.amount = 12.0f; pe.attack = 0.0f; pe.decay = 100.0f; pe.sustain = 0.25f; pe.release = 50.0f;
            expectWithinAbsoluteError (pe.valueAt (0.0), 1.0f, 0.001f);
            expectWithinAbsoluteError (pe.valueAt (0.5), 0.25f, 0.001f);
            expectWithinAbsoluteError (pe.valueAt (0.5, 0.4), 0.0f, 0.001f);
            expect (pe.valueAt (0.42, 0.4) < 0.25f && pe.valueAt (0.42, 0.4) > 0.0f);
        }
    }
};

// 3.2.1 : aucun saut brusque dans le son (pas de clic), quelles que soient les coupures.
struct ClickTests final : public juce::UnitTest
{
    ClickTests() : juce::UnitTest ("Clics", "dko") {}

    // Une « 808 » : sinus grave de 2 s qui commence et finit loin de zéro (le pire cas).
    static std::shared_ptr<SampleData> bass()
    {
        auto d = std::make_shared<SampleData>();
        d->rate = 44100.0;
        d->forward.setSize (1, 88200);
        for (int i = 0; i < 88200; ++i)
            d->forward.setSample (0, i, 0.8f * (float) std::cos (juce::MathConstants<double>::twoPi * 55.0 * i / 44100.0));
        d->reversed.makeCopyOf (d->forward);
        for (int i = 0; i < 88200; ++i)
            d->reversed.setSample (0, i, d->forward.getSample (0, 88199 - i));
        return d;
    }

    // Plus grand écart entre deux échantillons voisins (un clic = un grand saut).
    static float render (SequencerEngine& engine, int samples, std::function<void (int)> each = {})
    {
        juce::AudioBuffer<float> out (2, samples);
        out.clear();
        SequencerEngine::Host host;
        juce::MidiBuffer midi;
        for (int done = 0; done < samples; done += 512)
        {
            if (each) each (done);
            juce::AudioBuffer<float> part (out.getArrayOfWritePointers(), 2, done, juce::jmin (512, samples - done));
            SequencerEngine::Outputs o;
            o.main = &part;
            engine.render (o, part.getNumSamples(), host, midi);
        }
        float worst = 0.0f;
        for (int ch = 0; ch < 2; ++ch)
        {
            const auto* d = out.getReadPointer (ch);
            for (int i = 1; i < samples; ++i)
                worst = juce::jmax (worst, std::abs (d[i] - d[i - 1]));
        }
        return worst;
    }

    void runTest() override
    {
        // Pente naturelle maximale du sinus (gain de piste et panoramique compris) : un clic la dépasse de loin.
        const auto natural = 0.8f * juce::MathConstants<float>::twoPi * 55.0f / 44100.0f * 1.5f;
        const auto limit = natural * 3.0f;

        for (int voices : { 1, 8 })
        {
            beginTest ("Roulements sur une 808, " + juce::String (voices) + " voix : pas de clic");
            SequencerEngine engine;
            engine.prepare (44100.0);
            auto snap = std::make_shared<EngineSnapshot>();
            snap->kit = Kit::makeDefault();
            snap->kit.sync = false;
            snap->kit.tempo = 140.0;
            auto& t = snap->kit.tracks[0];
            t.voices = voices;
            for (int st = 0; st < 16; ++st)
            {
                t.steps[0][(size_t) st] = st % 3 == 0 ? 1.0f : 0.0f;
                t.rolls[0][(size_t) st] = 4;
            }
            t.edit.end = 0.3f;                    // marqueur de fin au milieu du son
            snap->samples.assign (snap->kit.tracks.size(), nullptr);
            snap->samples[0] = bass();
            engine.setSnapshot (snap);
            engine.setInternalPlaying (true);
            const auto worst = render (engine, 44100 * 2);
            logMessage ("saut max " + juce::String (worst, 4) + " (limite " + juce::String (limit, 4) + ")");
            expect (worst < limit, "saut brusque : " + juce::String (worst));
        }

        beginTest (juce::String::fromUTF8 ("Changements pendant la lecture (filtre, Muet, son, circuit) : pas de clic"));
        {
            SequencerEngine engine;
            engine.prepare (44100.0);
            auto base = std::make_shared<EngineSnapshot>();
            base->kit = Kit::makeDefault();
            base->kit.sync = false;
            base->kit.tracks[0].steps[0][0] = 1.0f;
            base->samples.assign (base->kit.tracks.size(), nullptr);
            base->samples[0] = bass();
            engine.setSnapshot (base);
            engine.setInternalPlaying (true);

            std::vector<std::shared_ptr<EngineSnapshot>> keep;
            const auto worst = render (engine, 44100, [&] (int done)
            {
                auto s = std::make_shared<EngineSnapshot> (*base);
                auto& t = s->kit.tracks[0];
                const auto phase = done / 4096;
                t.filter = phase % 3 == 0 ? -0.5f : (phase % 3 == 1 ? 0.4f : 0.0f);   // passe-bas ↔ passe-haut ↔ neutre
                t.filterType = phase % 5;
                t.drive = phase % 2 == 0 ? 0.6f : 0.0f;
                t.mute = phase % 4 == 3;
                t.level = phase % 2 == 0 ? 0.9f : 0.6f;
                if (phase == 6)
                    s->samples[0] = bass();       // son remplacé à chaud
                keep.push_back (s);
                engine.setSnapshot (s);
            });
            logMessage ("saut max " + juce::String (worst, 4));
            expect (worst < limit, "saut brusque : " + juce::String (worst));
        }

        beginTest ("Filtre : passe-bas, passe-haut, circuits stables");
        for (int type = 0; type < numFilterTypes; ++type)
        {
            TrackFilter f;
            f.prepare (44100.0, 256);
            const auto measure = [&f, type] (float amount, double hz)
            {
                f.reset();
                std::vector<float> l (256), r (256);
                double peak = 0.0;
                for (int block = 0; block < 40; ++block)
                {
                    for (int i = 0; i < 256; ++i)
                        l[(size_t) i] = r[(size_t) i] = 0.2f * (float) std::sin (juce::MathConstants<double>::twoPi * hz * (block * 256 + i) / 44100.0);
                    f.process (l.data(), r.data(), 256, { amount, type, 0.0f, 0.2f, true });
                    if (block > 20)
                        for (auto v : l) peak = juce::jmax (peak, (double) std::abs (v));
                }
                return peak;
            };
            const auto lowInLp = measure (-0.7f, 60.0), highInLp = measure (-0.7f, 8000.0);
            const auto lowInHp = measure (0.7f, 60.0), highInHp = measure (0.7f, 8000.0);
            if (type != filterComb)   // le peigne n'est pas un passe-bas / passe-haut
            {
                expect (highInLp < lowInLp * 0.3, filterTypeName (type) + " passe-bas");
                expect (lowInHp < highInHp * 0.3, filterTypeName (type) + " passe-haut");
            }

            // Résonance et drive au maximum : le son reste fini et borné.
            f.reset();
            juce::Random rnd (type);
            std::vector<float> l (256), r (256);
            float peak = 0.0f;
            for (int block = 0; block < 200; ++block)
            {
                for (int i = 0; i < 256; ++i)
                    l[(size_t) i] = r[(size_t) i] = rnd.nextFloat() * 2.0f - 1.0f;
                f.process (l.data(), r.data(), 256, { (block % 2 == 0 ? -1.0f : 1.0f) * (float) (block % 50) / 50.0f, type, 1.0f, 1.0f, block % 3 == 0 });
                for (auto v : l) { expect (std::isfinite (v)); peak = juce::jmax (peak, std::abs (v)); }
            }
            expect (peak < 8.0f, filterTypeName (type) + " borne : " + juce::String (peak));
        }
    }
};

static ClickTests clickTests;
static MutationTests mutationTests;

static KitTests kitTests;
static NameTests nameTests;
static MapTests mapTests;
static UpdateScriptTests updateScriptTests;
static SortTests sortTests;
static DetectionTests detectionTests;

// Écrit tout sur la sortie standard : visible dans les journaux de GitHub sur tous les systèmes
// (sous Windows, le journal JUCE par défaut part dans le débogueur, invisible en CI).
struct ConsoleRunner final : public juce::UnitTestRunner
{
    void logMessage (const juce::String& message) override   { std::cout << message.toStdString() << std::endl; }
};

int main()
{
    ConsoleRunner runner;
    runner.setAssertOnFailure (false);
    runner.runTestsInCategory ("dko");

    int failures = 0;
    for (int i = 0; i < runner.getNumResults(); ++i)
        failures += runner.getResult (i)->failures;

    std::cout << (failures == 0 ? "TOUS LES TESTS PASSENT" : "ECHECS : " + std::to_string (failures)) << std::endl;
    return failures == 0 ? 0 : 1;
}
