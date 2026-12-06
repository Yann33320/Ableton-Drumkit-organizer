#pragma once

#include "Fingerprint.h"
#include <functional>

namespace dko
{
enum class GroupType { exact, near, sameName };

// Un groupe d'alerte : plusieurs fichiers qui sont (peut-être) le même son.
struct DuplicateGroup
{
    GroupType type = GroupType::exact;
    std::vector<int> members;          // indices dans la liste des sons, le conseillé en premier
    std::vector<float> scores;         // ressemblance de chaque membre avec le conseillé (quasi-doublons)
    float score = 100.0f;              // le plus petit des scores ci-dessus
    juce::String key;                  // identifiant stable, pour retenir la décision de l'utilisateur
    juce::String name;                 // nom affiché : celui du fichier conseillé
};

namespace DuplicateFinder
{
    // Forme les groupes : exacts, puis quasi-doublons (un seul son par groupe de copies exactes),
    // puis noms identiques aux sons différents. Un fichier n'apparaît qu'une fois par type.
    std::vector<DuplicateGroup> findGroups (const std::vector<SoundInfo>& sounds,
                                            float threshold,
                                            const std::function<bool()>& shouldStop = {});

    // « Kick (1).WAV », « kick copy.wav », « KICK - Copie.wav » → « kick ».
    juce::String normaliseName (const juce::String& fileName);

    // Vrai si a est un meilleur exemplaire à garder que b : sans perte, plus de bits,
    // fréquence plus haute, puis le plus ancien.
    bool isBetterKeeper (const SoundInfo& a, const SoundInfo& b);

    juce::String typeLabel (GroupType);
}
} // namespace dko
