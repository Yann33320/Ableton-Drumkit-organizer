#include "Classifier.h"
#include <cmath>

namespace dko
{
namespace Category
{
    namespace
    {
        struct Custom
        {
            juce::SpinLock lock;
            juce::StringArray names;
            juce::Array<juce::int64> colours;
        };
        Custom& custom()
        {
            static Custom c;
            return c;
        }
    }

    juce::String defaultName (int id)
    {
        static const char* names[] = { "Kick", "Snare", "Clap", "Hi-hat fermé", "Hi-hat ouvert", "Cymbale", "Tom",
                                       "Percussion", "808", "FX", "Voix", "Non classé" };
        return juce::isPositiveAndBelow (id, (int) firstCustom) ? juce::String::fromUTF8 (names[id]) : juce::String();
    }

    juce::String key (int id)
    {
        if (id < firstCustom)
            return defaultName (id);
        return "Perso " + juce::String (id - firstCustom + 1);
    }

    juce::String name (int id)
    {
        if (! juce::isPositiveAndBelow (id, (int) count))
            return {};
        auto& c = custom();
        const juce::SpinLock::ScopedLockType sl (c.lock);
        const auto n = c.names[id].trim();
        return n.isNotEmpty() ? n : (id < firstCustom ? defaultName (id) : key (id));
    }

    bool isUsed (int id)
    {
        if (! juce::isPositiveAndBelow (id, (int) count))
            return false;
        if (id < firstCustom)
            return true;
        auto& c = custom();
        const juce::SpinLock::ScopedLockType sl (c.lock);
        return c.names[id].trim().isNotEmpty();
    }

    juce::uint32 colourOverride (int id)
    {
        auto& c = custom();
        const juce::SpinLock::ScopedLockType sl (c.lock);
        return juce::isPositiveAndBelow (id, c.colours.size()) ? (juce::uint32) c.colours[id] : 0u;
    }

    void setCustomisation (const juce::StringArray& names, const juce::Array<juce::int64>& colours)
    {
        auto& c = custom();
        const juce::SpinLock::ScopedLockType sl (c.lock);
        c.names = names;
        c.colours = colours;
        while (c.names.size() < count)   c.names.add ({});
        while (c.colours.size() < count) c.colours.add (0);
    }

    int fromName (const juce::String& n)
    {
        const auto t = n.trim();
        if (t.isEmpty())
            return -1;
        for (int i = 0; i < count; ++i)
            if (key (i).equalsIgnoreCase (t) || (isUsed (i) && name (i).equalsIgnoreCase (t)) || defaultName (i).equalsIgnoreCase (t))
                return i;
        return -1;
    }
}

namespace
{
    // Mots-clés par défaut. Un mot de 4 lettres ou plus est aussi trouvé à l'intérieur d'un mot
    // (« kicks », « snareroll ») ; les plus courts (« bd », « hh ») doivent être seuls.
    const char* defaultCategories =
        "# Mots-clés du tri, un ligne par catégorie : « Catégorie: mot, mot, deux mots ».\n"
        "# Cherchés dans le nom du fichier, puis dans ses dossiers. Majuscules et accents sans importance.\n"
        "# Après modification : Réglages > Recharger les mots-clés.\n"
        "Kick: kick, kik, kck, bd, bassdrum, bass drum, grosse caisse\n"
        "Snare: snare, snr, sd, caisse claire, rimshot snare\n"
        "Clap: clap, clp, handclap, snap, snaps, finger snap\n"
        "Hi-hat fermé: hh, hat, hats, hihat, hi hat, chh, ch, closed hat, closed hihat, closed\n"
        "Hi-hat ouvert: oh, ohh, open hat, open hihat, open hi hat, openhat, open\n"
        "Cymbale: crash, ride, cymbal, cym, china, splash, cymbale\n"
        "Tom: tom, toms, floor tom, tomtom\n"
        "Percussion: perc, percs, percussion, shaker, tambourine, tamb, conga, bongo, cowbell, rim, rimshot, clave, "
        "woodblock, block, triangle, guiro, cabasa, timbale, maracas, bell\n"
        "808: 808, 808s, sub, bass, reese, 909 bass\n"
        "FX: fx, sfx, riser, rise, sweep, impact, downlifter, uplifter, noise, transition, whoosh, reverse, rev, glitch\n"
        "Voix: vox, vocal, vocals, voice, chant, shout, adlib, adlibs, phrase, spoken, choir\n";

    const char* defaultGenres =
        "# Genres, déduits du nom du pack ou du dossier du kit : « Genre: mot, mot ».\n"
        "Trap: trap\n"
        "Drill: drill\n"
        "Hip-Hop: hiphop, hip hop, rap, boom bap, boombap\n"
        "Lo-Fi: lofi, lo fi\n"
        "R&B: rnb, r&b, r and b\n"
        "House: house, deep house, tech house\n"
        "Techno: techno\n"
        "Drum & Bass: dnb, drum and bass, drum n bass, jungle, neurofunk\n"
        "Dubstep: dubstep, riddim, brostep\n"
        "Afro: afro, afrobeat, afrobeats, amapiano, afrohouse\n"
        "Reggaeton: reggaeton, dembow, latin\n"
        "Phonk: phonk\n"
        "Pop: pop, kpop, k pop\n"
        "EDM: edm, bigroom, big room, future bass, electro\n"
        "Rock: rock, acoustic, live drums\n";

    double bandPower (const SoundInfo& s, int frame, int value)
    {
        const auto q = s.fingerprint[(size_t) (frame * Fingerprint::valuesPerFrame + value)];
        return std::pow (10.0, ((q / 4.0) - 60.0) / 10.0);
    }
}

Classifier::Classifier()
{
    setCategoryKeywords (defaultCategoryKeywords());
    setGenreKeywords (defaultGenreKeywords());
}

juce::String Classifier::defaultCategoryKeywords()   { return juce::String::fromUTF8 (defaultCategories); }
juce::String Classifier::defaultGenreKeywords()      { return juce::String::fromUTF8 (defaultGenres); }

std::vector<Classifier::Keywords> Classifier::parse (const juce::String& text)
{
    std::vector<Keywords> result;

    for (auto line : juce::StringArray::fromLines (text))
    {
        line = line.trim();
        if (line.isEmpty() || line.startsWith ("#") || ! line.contains (":"))
            continue;

        Keywords k;
        k.label = line.upToFirstOccurrenceOf (":", false, false).trim();

        for (auto& word : juce::StringArray::fromTokens (line.fromFirstOccurrenceOf (":", false, false), ",", {}))
        {
            auto tokens = tokenise (word);
            if (! tokens.isEmpty())
                k.words.push_back (tokens);
        }

        if (k.label.isNotEmpty() && ! k.words.empty())
            result.push_back (std::move (k));
    }

    return result;
}

void Classifier::setCategoryKeywords (const juce::String& text)
{
    // Seules les lignes dont le nom est une catégorie connue comptent, dans l'ordre des pads.
    categories.assign ((size_t) Category::count, {});
    for (auto& k : parse (text))
    {
        const auto id = Category::fromName (k.label);
        if (id >= 0 && id != Category::unsorted)
        {
            auto& target = categories[(size_t) id];
            target.label = Category::name (id);
            target.words.insert (target.words.end(), k.words.begin(), k.words.end());
        }
    }
}

void Classifier::setGenreKeywords (const juce::String& text)
{
    genres = parse (text);
}

void Classifier::loadFrom (const juce::File& dataFolder)
{
    const auto cats = dataFolder.getChildFile ("categories.txt");
    const auto gens = dataFolder.getChildFile ("genres.txt");

    if (! cats.existsAsFile() && dataFolder.createDirectory())
        cats.replaceWithText (defaultCategoryKeywords(), false, false, "\n");
    if (! gens.existsAsFile() && dataFolder.createDirectory())
        gens.replaceWithText (defaultGenreKeywords(), false, false, "\n");

    setCategoryKeywords (cats.existsAsFile() ? cats.loadFileAsString() : defaultCategoryKeywords());
    setGenreKeywords (gens.existsAsFile() ? gens.loadFileAsString() : defaultGenreKeywords());
}

juce::StringArray Classifier::tokenise (const juce::String& text)
{
    juce::StringArray tokens;
    juce::String current;
    juce::juce_wchar previous = 0;

    const auto flush = [&]
    {
        if (current.isNotEmpty())
            tokens.add (current.toLowerCase());
        current.clear();
    };

    for (auto p = text.getCharPointer(); ! p.isEmpty(); ++p)
    {
        const auto c = *p;

        if (! juce::CharacterFunctions::isLetterOrDigit (c) && c != '&')
        {
            flush();
            previous = 0;
            continue;
        }

        // Coupe « KickHard » en kick / hard et « Kick02 » en kick / 02.
        const auto caseChange = juce::CharacterFunctions::isLowerCase (previous) && juce::CharacterFunctions::isUpperCase (c);
        const auto digitChange = previous != 0 && juce::CharacterFunctions::isDigit (previous) != juce::CharacterFunctions::isDigit (c);
        if (caseChange || digitChange)
            flush();

        current += c;
        previous = c;
    }

    flush();
    return tokens;
}

Classifier::Match Classifier::bestMatch (const std::vector<Keywords>& lists, const juce::StringArray& tokens)
{
    struct Hit { int index, start, end, length; };
    std::vector<Hit> hits;

    for (int k = 0; k < (int) lists.size(); ++k)
    {
        for (auto& words : lists[(size_t) k].words)
        {
            for (int t = 0; t + words.size() <= tokens.size(); ++t)
            {
                bool ok = true;
                for (int w = 0; w < words.size() && ok; ++w)
                {
                    const auto& token = tokens[t + w];
                    const auto& word = words[w];
                    ok = token == word || (words.size() == 1 && word.length() >= 4 && token.contains (word));
                }

                if (ok)
                {
                    int length = 0;
                    for (auto& w : words)
                        length += w.length();
                    hits.push_back ({ k, t, t + words.size(), length });
                }
            }
        }
    }

    // Un mot couvert par un mot-clé plus long d'une autre catégorie ne compte pas
    // (« open hat » l'emporte sur « hat »).
    std::vector<Hit> kept;
    for (auto& h : hits)
    {
        bool covered = false;
        for (auto& o : hits)
            covered = covered || (o.index != h.index && o.start <= h.start && o.end >= h.end && (o.end - o.start) > (h.end - h.start));
        if (! covered)
            kept.push_back (h);
    }

    Match m;
    for (auto& h : kept)
        if (h.length > m.length)
        {
            m.index = h.index;
            m.length = h.length;
        }

    for (auto& h : kept)
        m.ambiguous = m.ambiguous || h.index != m.index;

    return m;
}

Suggestion Classifier::suggest (const SoundInfo& s, const juce::String& root) const
{
    Suggestion result;
    const auto file = s.getFile();

    if (auto m = bestMatch (categories, tokenise (file.getFileNameWithoutExtension())); m.index >= 0)
        return { m.index, Suggestion::Source::name, ! m.ambiguous };

    // Dossiers, du plus proche au dossier suivi.
    const juce::File top (root);
    for (auto dir = file.getParentDirectory(); dir.getFullPathName().isNotEmpty(); dir = dir.getParentDirectory())
    {
        if (auto m = bestMatch (categories, tokenise (dir.getFileName())); m.index >= 0)
            return { m.index, Suggestion::Source::folder, ! m.ambiguous };

        if (root.isEmpty() || dir == top || ! dir.isAChildOf (top) || dir.isRoot())
            break;
    }

    return bySound (s);
}

bool Classifier::isLikelyLoop (const SoundInfo& s)
{
    // 1. Le nom du fichier et ses deux dossiers parents.
    const auto file = juce::File (s.path);
    const auto name = file.getFileNameWithoutExtension().toLowerCase();
    const auto folders = (file.getParentDirectory().getFileName() + " " + file.getParentDirectory().getParentDirectory().getFileName()).toLowerCase();

    const auto says = [] (const juce::String& text, std::initializer_list<const char*> words)
    {
        const auto tokens = tokenise (text);
        for (auto* w : words)
            if (tokens.contains (w))
                return true;
        return false;
    };
    const auto compact = name.removeCharacters (" _-.");
    if (compact.contains ("oneshot") || says (name, { "hit", "shot" }))
        return false;
    if (compact.contains ("loop") || compact.contains ("boucle"))
        return true;
    for (int i = 0; i + 3 <= compact.length(); ++i)   // « 120bpm », « 90bpm »
        if (compact.substring (i).startsWith ("bpm") && i >= 2 && juce::CharacterFunctions::isDigit (compact[i - 1]))
            return true;
    if (folders.removeCharacters (" _-.").contains ("oneshot"))
        return false;
    if (says (folders, { "loop", "loops", "boucle", "boucles" }))
        return true;

    // 2. Par le son : court = son seul ; long = boucle ; entre les deux, plusieurs attaques = boucle.
    if (s.activeDuration < 1.2)
        return false;
    if (s.activeDuration >= 6.0)
        return true;

    int onsets = 0;
    const auto frames = s.numFrames();
    int low = 255;
    for (int f = 0; f < frames; ++f)
    {
        const int v = s.fingerprint[(size_t) (f * Fingerprint::valuesPerFrame)];
        if (v - low >= 32)          // remontée de 8 dB : nouvelle attaque
        {
            ++onsets;
            low = v;
        }
        low = juce::jmin (low, v);
        if (f == 0) low = v;
    }
    return onsets >= 2;
}

Suggestion Classifier::bySound (const SoundInfo& s) const
{
    Suggestion result;
    const auto frames = s.numFrames();

    if (! s.readable || frames == 0)
        return result;

    // Les ~200 premières ms : part d'énergie dans les basses (< 165 Hz) et dans les aigus (> 2,8 kHz).
    const auto attack = juce::jmin (frames, 4);
    double low = 0.0, high = 0.0, total = 0.0;

    for (int f = 0; f < attack; ++f)
        for (int b = 0; b < Fingerprint::numBands; ++b)
        {
            const auto p = bandPower (s, f, 1 + b);
            total += p;
            if (b < 4)   low += p;
            if (b >= 12) high += p;
        }

    if (total <= 0.0)
        return result;

    low /= total;
    high /= total;

    // Décroissance : temps pour perdre 20 dB après le pic.
    int peakFrame = 0;
    for (int f = 1; f < frames; ++f)
        if (s.fingerprint[(size_t) (f * Fingerprint::valuesPerFrame)] > s.fingerprint[(size_t) (peakFrame * Fingerprint::valuesPerFrame)])
            peakFrame = f;

    const auto peak = (int) s.fingerprint[(size_t) (peakFrame * Fingerprint::valuesPerFrame)];
    int end = frames;
    for (int f = peakFrame + 1; f < frames && end == frames; ++f)
        if (peak - (int) s.fingerprint[(size_t) (f * Fingerprint::valuesPerFrame)] > 80)   // 80 pas = 20 dB
            end = f;

    const auto decay = (end - peakFrame) * Fingerprint::frameSize / Fingerprint::analysisRate;
    const auto duration = s.activeDuration;

    int category = Category::unsorted;

    if (duration > 2.5 && low < 0.5)
        category = Category::fx;
    else if (low > 0.6)
        category = (duration > 0.9 || decay > 0.6) ? Category::bass808 : Category::kick;
    else if (high > 0.5)
        category = duration < 0.35 ? Category::closedHat : duration < 1.2 ? Category::openHat : Category::cymbal;
    else if (duration < 0.8)
        category = low > 0.35 ? Category::tom : Category::snare;

    if (category != Category::unsorted)
    {
        result.category = category;
        result.source = Suggestion::Source::sound;
    }

    return result;
}

juce::String Classifier::suggestGenre (const juce::String& path, const juce::String& root) const
{
    const juce::File file (path), top (root);

    for (auto dir = file.getParentDirectory(); dir.getFullPathName().isNotEmpty(); dir = dir.getParentDirectory())
    {
        if (auto m = bestMatch (genres, tokenise (dir.getFileName())); m.index >= 0)
            return genres[(size_t) m.index].label;

        if (root.isEmpty() || dir == top || ! dir.isAChildOf (top) || dir.isRoot())
            break;
    }

    if (auto m = bestMatch (genres, tokenise (file.getFileNameWithoutExtension())); m.index >= 0)
        return genres[(size_t) m.index].label;

    return {};
}

juce::StringArray Classifier::genreNames() const
{
    juce::StringArray names;
    for (auto& g : genres)
        names.addIfNotAlreadyThere (g.label);
    return names;
}
} // namespace dko
