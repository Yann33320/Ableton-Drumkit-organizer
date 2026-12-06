#pragma once

#include "Fingerprint.h"
#include <functional>

// Carte des sons (v2) : chaque son devient un point, rapproché des sons qui lui
// ressemblent. Tout part des empreintes déjà en cache : pas de nouveau scan,
// pas d'intelligence artificielle, seulement un peu de géométrie.
namespace dko
{
namespace SoundMap
{
    // Portrait d'un son en quelques nombres comparables entre eux :
    // couleur du son (16 bandes, volume retiré), forme de l'attaque et de la
    // chute (8 tranches), longueur. Vide si le son n'a pas d'empreinte.
    constexpr int descriptorSize = Fingerprint::numBands + 8 + 1;
    std::vector<float> describe (const SoundInfo&);

    // Distance entre deux portraits (0 = identiques), et sa version en %.
    float distance (const std::vector<float>& a, const std::vector<float>& b);
    float closeness (float distance);   // 100 % = identiques, ~0 % = très différents

    struct Neighbour { int index = -1; float percent = 0.0f; };

    // Les k sons les plus proches de target (lui-même exclu), du plus proche au moins proche.
    // Les portraits vides sont ignorés.
    std::vector<Neighbour> nearest (const std::vector<std::vector<float>>& portraits, int target, int k);

    struct Point { float x = 0.5f, y = 0.5f; bool placed = false; };

    // Place les sons sur un carré de 0 à 1. Même entrée = même carte (aucun hasard).
    // shouldStop est appelé de temps en temps : vrai = abandon (renvoie une carte vide).
    std::vector<Point> layout (const std::vector<std::vector<float>>& portraits,
                               std::function<bool()> shouldStop = {},
                               std::function<void (float)> progress = {});
}
} // namespace dko
