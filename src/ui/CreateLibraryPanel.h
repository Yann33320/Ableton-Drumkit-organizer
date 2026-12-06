#pragma once

#include "Theme.h"
#include "../AppState.h"

// Fenêtre « Créer la bibliothèque propre », posée par-dessus la page. Elle dit exactement ce qui
// va se passer (sons copiés, doublons laissés de côté, place nécessaire), puis suit la copie,
// qui peut être interrompue sans rien abîmer.
class CreateLibraryPanel final : public juce::Component,
                                 private juce::ChangeListener,
                                 private juce::Timer
{
public:
    explicit CreateLibraryPanel (AppState&);
    ~CreateLibraryPanel() override;

    void open();
    std::function<void()> onClose;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    enum class Step { setup, copying, done };

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void updatePlan();
    void chooseFolder();
    void close();

    AppState& state;
    Step step = Step::setup;
    juce::File output;
    dko::LibraryPlan plan;
    bool hasPlan = false;

    juce::TextButton chooseButton { juce::String::fromUTF8 ("Choisir…") };
    juce::TextButton cancelButton { "Annuler" }, createButton, stopButton { "Interrompre" };
    juce::TextButton openButton { "Ouvrir le dossier" }, closeButton { "Fermer" };
    std::unique_ptr<juce::FileChooser> chooser;

    juce::Rectangle<int> box;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CreateLibraryPanel)
};
