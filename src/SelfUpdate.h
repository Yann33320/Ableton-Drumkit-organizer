#pragma once

#include <juce_core/juce_core.h>

// Installation d'une mise à jour téléchargée, depuis le plugin.
// Un plugin ne peut pas remplacer ses propres fichiers pendant qu'Ableton l'utilise :
// on lance donc un petit script d'installation, visible à l'écran, qui attend la
// fermeture d'Ableton, remplace le plugin, puis invite à rouvrir Ableton.
// Windows : PowerShell avec demande d'autorisation administrateur (dossier Program Files).
// Mac : script ouvert dans Terminal, dossiers Plug-Ins de l'utilisateur.
namespace SelfUpdate
{
    // Où le plugin sera installé (dossiers standard + l'exemplaire en cours d'utilisation s'il est ailleurs).
    juce::StringArray installTargets();

    // Les exemplaires installés sous l'ancien nom (Drumkit Organizer), retirés après l'installation.
    juce::StringArray legacyTargets();

    // Le texte du script, pour ce système (séparé pour pouvoir le relire et le tester).
    juce::String makeScript (const juce::File& zip, const juce::String& version);
    juce::String makeWindowsScript (const juce::File& zip, const juce::String& version, const juce::StringArray& targets,
                                    const juce::StringArray& legacy = {});
    juce::String makeMacScript (const juce::File& zip, const juce::String& version, const juce::StringArray& targets,
                                const juce::StringArray& legacy = {});

    // Écrit le script et le lance. Faux (avec un message) si le lancement a échoué.
    bool launchInstaller (const juce::File& zip, const juce::String& version, juce::String& error);
}
