#pragma once

// Mesures de la fenêtre principale (Twinless 2.8). Toute l'interface est dessinée à cette taille,
// puis agrandie ou réduite d'un bloc quand on redimensionne la fenêtre : les proportions et les
// espaces restent identiques, rien ne se chevauche.
namespace layout
{
    constexpr int designWidth = 1440;
    constexpr int designHeight = 900;
    constexpr int topBarHeight = 72;

    constexpr int columnWidth = 290;        // colonne des pistes, la même sur la Carte et le Séquenceur
    constexpr int stripWidth = 44;          // flèches d'action (Carte) ou poignées MIDI (Séquenceur)
    constexpr int rowTop = 96;              // première piste : même hauteur sur les deux écrans
    constexpr int rowHeight = 56;
    constexpr int miniMapHeight = 132;
}
