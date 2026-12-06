#pragma once

#include "Fingerprint.h"
#include <map>

// Ce qui est gardé sur le disque entre deux ouvertures du plugin, en JSON lisible :
// settings.json (dossiers suivis, réglages, décisions sur les groupes) et
// cache.json (le résumé de chaque fichier déjà analysé).
namespace dko
{
struct Settings
{
    juce::StringArray folders;
    float threshold = 90.0f;           // seuil des quasi-doublons, en %
    bool reduceAnimations = false;
    juce::int64 lastScan = 0;          // millisecondes depuis 1970, 0 = jamais
    std::map<juce::String, juce::String> decisions;   // clé de groupe → "keep:<chemin>" ou "both"
};

namespace Library
{
    // ~/Library/Application Support/DrumkitOrganizer (Mac), %APPDATA%\DrumkitOrganizer (Windows).
    juce::File defaultDataFolder();

    Settings loadSettings (const juce::File& folder);
    bool saveSettings (const juce::File& folder, const Settings&);

    std::vector<SoundInfo> loadCache (const juce::File& folder);
    bool saveCache (const juce::File& folder, const std::vector<SoundInfo>&);

    juce::var toVar (const SoundInfo&);
    SoundInfo fromVar (const juce::var&);
}
} // namespace dko
