#pragma once

#include "Theme.h"
#include "../AppState.h"
#include "../UpdateChecker.h"

// Page Réglages : seuil des quasi-doublons, animations, mots-clés du tri, scan complet, mises à jour.
class SettingsPage final : public juce::Component, private juce::ChangeListener
{
public:
    explicit SettingsPage (AppState&);
    ~SettingsPage() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    std::function<void()> onWhatsNew;   // bouton « Quoi de neuf » à côté du numéro de version

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void showUpdateStatus (const UpdateChecker::Status&);
    void confirmInstall();

    AppState& state;
    juce::Slider threshold { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    juce::ToggleButton reduceAnimations { juce::String::fromUTF8 ("Réduire les animations") };
    juce::ToggleButton uiSounds { juce::String::fromUTF8 ("Petit son au survol de la carte") };
    juce::TextButton fullScanButton { "Lancer un scan complet" };
    juce::TextButton updateButton { juce::String::fromUTF8 ("Vérifier les mises à jour") };
    juce::TextButton whatsNewButton { "Quoi de neuf" };
    juce::String updateText;
    UpdateChecker updateChecker;
    juce::File downloadedUpdate;
    juce::String downloadedVersion;

    juce::TextButton categoriesButton { juce::String::fromUTF8 ("Mots-clés des catégories") };
    juce::TextButton genresButton { juce::String::fromUTF8 ("Mots-clés des genres") };
    juce::TextButton reloadButton { "Recharger" };

    juce::Rectangle<int> detectionBlock, sortBlock, scanBlock, updateBlock;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SettingsPage)
};
