#pragma once

#include "Theme.h"
#include "../AppState.h"

// Page Bibliothèque : les dossiers de samples suivis, le résumé et le bouton Actualiser.
class LibraryPage final : public juce::Component,
                          public juce::FileDragAndDropTarget,
                          private juce::ChangeListener
{
public:
    explicit LibraryPage (AppState&);
    ~LibraryPage() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray&) override   { return true; }
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override  { dragging = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override             { dragging = false; repaint(); }

private:
    struct FolderRow final : public juce::Component
    {
        FolderRow (LibraryPage&, juce::String path);
        void paint (juce::Graphics&) override;
        void resized() override;

        LibraryPage& owner;
        juce::String path;
        juce::TextButton removeButton { juce::String::fromUTF8 ("×") };
    };

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void rebuildRows();
    void chooseFolder();

    AppState& state;
    juce::OwnedArray<FolderRow> rows;
    juce::TextButton addButton { juce::String::fromUTF8 ("+ Ajouter un dossier") };
    juce::TextButton chooseButton { juce::String::fromUTF8 ("Choisir un dossier") };
    juce::TextButton refreshButton { "Actualiser" };
    std::unique_ptr<juce::FileChooser> chooser;
    bool dragging = false;

    juce::Rectangle<int> listArea, summaryArea, emptyArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LibraryPage)
};
