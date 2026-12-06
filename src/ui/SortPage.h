#pragma once

#include "Theme.h"
#include "../AppState.h"

// Page Tri : une grille de pads, un par catégorie, avec le nombre de sons. Clic sur un pad :
// ses sons à droite, chacun avec sa catégorie suggérée (LED ambre « à vérifier » quand l'outil
// hésite), écoute en un clic et correction avec « Changer ». Seuls les sons qui iront dans la
// bibliothèque propre sont listés (les doublons écartés n'y sont pas).
class SortPage final : public juce::Component,
                       private juce::ChangeListener,
                       private juce::ListBoxModel
{
public:
    explicit SortPage (AppState&);
    ~SortPage() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;

private:
    struct Pad final : public juce::Button
    {
        Pad (SortPage&, int category);
        void paintButton (juce::Graphics&, bool over, bool down) override;

        SortPage& owner;
        int category;
    };

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    int getNumRows() override                       { return (int) rows.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;

    void rebuild();
    void rebuildFilters();
    void selectPad (int category);
    void changeCategory (std::vector<int> sounds, juce::Component* anchor);
    void chooseKitGenre();
    bool passesFilters (int sound) const;

    AppState& state;
    std::shared_ptr<const dko::ScanResults> results;
    int currentPad = dko::Category::kick;
    std::array<int, dko::Category::count> counts {}, unsure {};
    std::vector<int> rows;                          // sons du pad affiché
    int playingRow = -1;

    juce::OwnedArray<Pad> pads;
    juce::ComboBox genreFilter, kitFilter;
    juce::StringArray kitPaths;                     // dans l'ordre de kitFilter (id - 2)
    juce::TextButton kitGenreButton;
    juce::TextButton byTypeChip { "Par type" }, byKitChip { "Par drumkit" };
    bool byKit = false;                             // liste : sons du pad choisi, ou tous les sons rangés par drumkit
    juce::ListBox list { "sons", this };
    juce::TextButton confirmButton, changeAllButton { juce::String::fromUTF8 ("Tout déplacer…") };
    juce::TextButton createButton { juce::String::fromUTF8 ("Créer la bibliothèque propre…") };

    juce::Rectangle<int> filterBar, grid, listPane, footer;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SortPage)
};
