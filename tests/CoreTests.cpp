// Tests automatiques du moteur (empreintes, doublons, cache, scan).
// Lancés par GitHub à chaque modification, sur Mac et sur Windows.
// Les sons de test sont générés à la volée : aucun fichier audio dans le dépôt.

#include "../src/core/Scanner.h"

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
        expect (kits.getChildFile ("Pack F/notes.txt").replaceWithText ("à ignorer"));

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
        auto missing = engine.scan ({ kits.getFullPathName(), root.getChildFile ("Disque débranché").getFullPathName() }, 90.0f, {});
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

static NameTests nameTests;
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
