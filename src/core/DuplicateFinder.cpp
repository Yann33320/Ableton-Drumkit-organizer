#include "DuplicateFinder.h"
#include <algorithm>
#include <iterator>
#include <map>
#include <numeric>

namespace dko::DuplicateFinder
{
namespace
{
    struct UnionFind
    {
        explicit UnionFind (size_t n) : parent (n) { std::iota (parent.begin(), parent.end(), 0); }

        int find (int i)
        {
            while (parent[(size_t) i] != i)
                i = parent[(size_t) i] = parent[(size_t) parent[(size_t) i]];
            return i;
        }

        void unite (int a, int b) { parent[(size_t) find (a)] = find (b); }

        std::vector<int> parent;
    };

    void sortByKeeper (std::vector<int>& members, const std::vector<SoundInfo>& sounds)
    {
        std::sort (members.begin(), members.end(), [&] (int a, int b)
        {
            if (isBetterKeeper (sounds[(size_t) a], sounds[(size_t) b])) return true;
            if (isBetterKeeper (sounds[(size_t) b], sounds[(size_t) a])) return false;
            return sounds[(size_t) a].path < sounds[(size_t) b].path;
        });
    }

    DuplicateGroup makeGroup (GroupType type, std::vector<int> members, const std::vector<SoundInfo>& sounds)
    {
        sortByKeeper (members, sounds);

        DuplicateGroup g;
        g.type = type;
        g.members = std::move (members);
        g.scores.assign (g.members.size(), 100.0f);
        g.name = sounds[(size_t) g.members.front()].getName();

        juce::StringArray paths;
        for (auto m : g.members)
            paths.add (sounds[(size_t) m].path);
        paths.sort (false);

        const juce::String prefix = type == GroupType::exact ? "x:" : type == GroupType::near ? "q:" : "n:";
        g.key = prefix + juce::String::toHexString (paths.joinIntoString ("\n").hashCode64());
        return g;
    }
}

juce::String typeLabel (GroupType t)
{
    switch (t)
    {
        case GroupType::exact:    return "EXACT";
        case GroupType::near:     return "QUASI";
        case GroupType::sameName: return juce::String::fromUTF8 ("MÊME NOM");
    }

    return {};
}

juce::String normaliseName (const juce::String& fileName)
{
    // Pas de juce::File ici : sous Windows, « / » n'est pas un séparateur et resterait dans le nom.
    auto s = fileName.fromLastOccurrenceOf ("/", false, false).fromLastOccurrenceOf ("\\", false, false);
    if (s.lastIndexOfChar ('.') > 0)
        s = s.upToLastOccurrenceOf (".", false, false);
    s = s.toLowerCase().trim();

    if (s.isEmpty())
        s = fileName.toLowerCase().trim();

    s = s.replaceCharacters ("_-.", "   ");

    // Retire les suffixes de copie en fin de nom, plusieurs fois si besoin : « (1) », « copy 2 », « copie »…
    for (bool changed = true; changed;)
    {
        changed = false;
        s = s.trim();

        if (s.endsWithChar (')'))
        {
            const auto open = s.lastIndexOfChar ('(');
            const auto inside = s.substring (open + 1, s.length() - 1).trim();

            if (open > 0 && inside.isNotEmpty() && inside.containsOnly ("0123456789"))
            {
                s = s.substring (0, open);
                changed = true;
                continue;
            }
        }

        for (auto word : { "copy", "copie" })
        {
            auto tokens = juce::StringArray::fromTokens (s, " ", {});
            tokens.removeEmptyStrings();

            if (tokens.size() >= 2 && tokens[tokens.size() - 1].containsOnly ("0123456789") && tokens[tokens.size() - 2] == word)
                tokens.removeRange (tokens.size() - 2, 2);
            else if (tokens.size() >= 2 && tokens[tokens.size() - 1] == word)
                tokens.remove (tokens.size() - 1);
            else
                continue;

            s = tokens.joinIntoString (" ");
            changed = true;
        }
    }

    auto tokens = juce::StringArray::fromTokens (s, " ", {});
    tokens.removeEmptyStrings();
    return tokens.joinIntoString (" ");
}

bool isBetterKeeper (const SoundInfo& a, const SoundInfo& b)
{
    const auto la = Fingerprint::isLossless (a.format), lb = Fingerprint::isLossless (b.format);
    if (la != lb)                   return la;
    if (a.bitDepth != b.bitDepth)   return a.bitDepth > b.bitDepth;
    if (std::abs (a.sampleRate - b.sampleRate) > 1.0)
                                    return a.sampleRate > b.sampleRate;
    if (a.modTime != b.modTime)     return a.modTime < b.modTime;
    // À égalité : le nom le plus court, souvent l'original (« Kick.wav » plutôt que « Kick (1).wav »).
    return a.getFile().getFileName().length() < b.getFile().getFileName().length();
}

std::vector<DuplicateGroup> findGroups (const std::vector<SoundInfo>& sounds, float threshold, const std::function<bool()>& shouldStop)
{
    std::vector<DuplicateGroup> exact, near, names;
    const auto stop = [&] { return shouldStop != nullptr && shouldStop(); };

    // 1. Doublons exacts : même empreinte exacte.
    std::map<juce::uint64, std::vector<int>> byHash;
    for (int i = 0; i < (int) sounds.size(); ++i)
        if (sounds[(size_t) i].readable && sounds[(size_t) i].exactHash != 0)
            byHash[sounds[(size_t) i].exactHash].push_back (i);

    // Un représentant par son distinct (le meilleur exemplaire de chaque groupe exact).
    std::vector<int> reps;
    std::vector<int> repOf (sounds.size(), -1);

    for (auto& [hash, members] : byHash)
    {
        if (members.size() > 1)
        {
            exact.push_back (makeGroup (GroupType::exact, members, sounds));
            reps.push_back (exact.back().members.front());
        }
        else
        {
            reps.push_back (members.front());
        }

        for (auto m : members)
            repOf[(size_t) m] = reps.back();
    }

    // 2. Quasi-doublons : on ne compare que des sons de durée proche (±10 %).
    std::sort (reps.begin(), reps.end(), [&] (int a, int b)
               { return sounds[(size_t) a].activeDuration < sounds[(size_t) b].activeDuration; });

    UnionFind sets (sounds.size());
    std::vector<bool> linked (sounds.size(), false);

    for (size_t i = 0; i < reps.size() && ! stop(); ++i)
    {
        const auto& a = sounds[(size_t) reps[i]];
        if (a.fingerprint.empty())
            continue;

        const auto maxDuration = a.activeDuration * 1.1 + 0.02;

        for (size_t j = i + 1; j < reps.size(); ++j)
        {
            const auto& b = sounds[(size_t) reps[j]];
            if (b.activeDuration > maxDuration)
                break;

            if (Fingerprint::similarity (a, b, threshold) >= threshold)
            {
                sets.unite (reps[i], reps[j]);
                linked[(size_t) reps[i]] = linked[(size_t) reps[j]] = true;
            }
        }
    }

    std::map<int, std::vector<int>> nearSets;
    for (auto r : reps)
        if (linked[(size_t) r])
            nearSets[sets.find (r)].push_back (r);

    for (auto& [root, members] : nearSets)
    {
        auto g = makeGroup (GroupType::near, members, sounds);
        const auto& keeper = sounds[(size_t) g.members.front()];

        for (size_t k = 1; k < g.members.size(); ++k)
            g.scores[k] = Fingerprint::similarity (keeper, sounds[(size_t) g.members[k]]);

        g.score = *std::min_element (g.scores.begin() + 1, g.scores.end());
        near.push_back (std::move (g));
    }

    // 3. Même nom, sons différents : un seul exemplaire par son distinct.
    std::map<juce::String, std::vector<int>> byName;
    for (int i = 0; i < (int) sounds.size(); ++i)
        byName[normaliseName (sounds[(size_t) i].getFile().getFileName())].push_back (i);

    for (auto& [name, members] : byName)
    {
        if (name.isEmpty() || members.size() < 2)
            continue;

        // Un seul exemplaire par son : les copies exactes et les quasi-doublons comptent pour un.
        std::vector<int> distinct;
        std::vector<int> seenSounds;

        for (auto m : members)
        {
            const auto rep = repOf[(size_t) m];
            if (rep < 0)
            {
                distinct.push_back (m);
                continue;
            }

            const auto sound = linked[(size_t) rep] ? sets.find (rep) : rep;

            if (std::find (seenSounds.begin(), seenSounds.end(), sound) == seenSounds.end())
            {
                seenSounds.push_back (sound);
                distinct.push_back (m);   // le fichier qui porte ce nom, pas son représentant
            }
        }

        if (distinct.size() >= 2)
            names.push_back (makeGroup (GroupType::sameName, distinct, sounds));
    }

    std::sort (near.begin(), near.end(), [] (const auto& a, const auto& b) { return a.score > b.score; });

    const auto byName_ = [] (const DuplicateGroup& a, const DuplicateGroup& b) { return a.name.compareNatural (b.name) < 0; };
    std::sort (exact.begin(), exact.end(), byName_);
    std::sort (names.begin(), names.end(), byName_);

    std::vector<DuplicateGroup> all;
    all.reserve (exact.size() + near.size() + names.size());
    for (auto* list : { &exact, &near, &names })
        std::move (list->begin(), list->end(), std::back_inserter (all));

    return all;
}
} // namespace dko::DuplicateFinder
