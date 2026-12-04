#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "UpdateChecker.h"

class PluginProcessor;

// La fenêtre du plugin. Elle n'effectue aucun calcul : elle affiche et transmet
// les choix de l'utilisateur aux autres modules (voir le document technique).
class MainView final : public juce::AudioProcessorEditor
{
public:
    explicit MainView (PluginProcessor&);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void showUpdateStatus (const UpdateChecker::Status&);

    // Un onglet vide, en attendant les fonctionnalités des étapes suivantes.
    class Placeholder final : public juce::Component
    {
    public:
        explicit Placeholder (juce::String textToShow) : text (std::move (textToShow)) {}
        void paint (juce::Graphics&) override;

    private:
        juce::String text;
    };

    Placeholder duplicatesTab { juce::String::fromUTF8 ("Doublons : arrive à l'étape 2") };
    Placeholder sortTab       { juce::String::fromUTF8 ("Tri : arrive à l'étape 4") };
    Placeholder journalTab    { juce::String::fromUTF8 ("Journal : arrive à l'étape 3") };
    Placeholder settingsTab   { juce::String::fromUTF8 ("Réglages : arrivent à l'étape 2") };

    juce::TabbedComponent tabs { juce::TabbedButtonBar::TabsAtTop };

    UpdateChecker updateChecker;
    juce::Label updateStatus;
    juce::TextButton updateButton;
    juce::File downloadedUpdate;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainView)
};
