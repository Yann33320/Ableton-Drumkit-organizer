#pragma once

#include "Fingerprint.h"
#include <map>

// Ce qui est gardé sur le disque entre deux ouvertures du plugin, en JSON lisible :
// settings.json (dossiers suivis, réglages, décisions sur les groupes et le tri) et
// cache.json (le résumé de chaque fichier déjà analysé).
namespace dko
{
struct Settings
{
    juce::StringArray folders;
    float threshold = 90.0f;           // seuil des quasi-doublons, en %
    bool reduceAnimations = false;
    bool uiSounds = true;              // petit son au survol des points de la carte
    juce::int64 lastScan = 0;          // millisecondes depuis 1970, 0 = jamais
    std::map<juce::String, juce::String> decisions;   // clé de groupe → "keep:<chemin>" ou "both"
    std::map<juce::String, juce::String> categories;  // chemin d'un son → catégorie choisie ou validée à la main
    std::map<juce::String, juce::String> kitGenres;   // dossier d'un kit → genre choisi à la main
    juce::String outputFolder;                        // dernier dossier de bibliothèque propre
    juce::StringArray favourites;                     // chemins des sons favoris (cœur sur la carte)
    juce::String lastSeenVersion;                     // dernière version ouverte (fenêtre « Quoi de neuf »)
    juce::StringArray categoryNames;                  // 3.3.1 : nom de chaque catégorie (vide = d'origine), par id
    juce::Array<juce::int64> categoryColours;         // couleur de chaque catégorie (0 = d'origine), par id
    juce::StringArray shortlist;                      // présélection de la carte (chemins)
    float defaultZoom = 0.0f;                         // zoom de la fenêtre à l'ouverture (0 = taille du projet)
};

namespace Library
{
    // ~/Library/Application Support/Twinless (Mac), %APPDATA%\Twinless (Windows).
    // Au premier lancement, reprend le contenu de l'ancien dossier « DrumkitOrganizer ».
    juce::File defaultDataFolder();
    bool migrateDataFolder (const juce::File& oldFolder, const juce::File& newFolder);

    Settings loadSettings (const juce::File& folder);
    bool saveSettings (const juce::File& folder, const Settings&);

    std::vector<SoundInfo> loadCache (const juce::File& folder);
    bool saveCache (const juce::File& folder, const std::vector<SoundInfo>&);

    // Outils partagés : écriture sans risque de fichier à moitié écrit, lecture JSON.
    bool writeAtomically (const juce::File& target, const juce::String& text);
    juce::var parseFile (const juce::File&);

    juce::var toVar (const SoundInfo&);
    SoundInfo fromVar (const juce::var&);
}
} // namespace dko
