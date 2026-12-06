#pragma once

#include "Theme.h"
#include "../AppState.h"

// Page Journal : une ligne par bibliothèque propre créée, la plus récente en haut.
// « Annuler » supprime exactement les fichiers copiés par cette création ; la ligne reste, grisée.
class JournalPage final : public juce::Component,
                          private juce::ChangeListener,
                          private juce::ListBoxModel
{
public:
    explicit JournalPage (AppState&);
    ~JournalPage() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    int getNumRows() override;
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void askUndo (const dko::JournalEntry&);

    AppState& state;
    juce::ListBox list { "journal", this };
    juce::String message;   // résultat du dernier « Annuler »

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (JournalPage)
};
