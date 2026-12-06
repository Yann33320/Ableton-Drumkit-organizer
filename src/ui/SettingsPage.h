#pragma once

#include "Theme.h"
#include "../AppState.h"
#include "../UpdateChecker.h"

// Page Réglages : seuil des quasi-doublons, animations, scan complet, mises à jour.
class SettingsPage final : public juce::Component, private juce::ChangeListener
{
public:
    explicit SettingsPage (AppState&);
    ~SettingsPage() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void showUpdateStatus (const UpdateChecker::Status&);

    AppState& state;
    juce::Slider threshold { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    juce::ToggleButton reduceAnimations { juce::String::fromUTF8 ("Réduire les animations") };
    juce::TextButton fullScanButton { "Lancer un scan complet" };
    juce::TextButton updateButton { juce::String::fromUTF8 ("Vérifier les mises à jour") };
    juce::String updateText;
    UpdateChecker updateChecker;
    juce::File downloadedUpdate;

    juce::Rectangle<int> detectionBlock, scanBlock, updateBlock;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SettingsPage)
};
