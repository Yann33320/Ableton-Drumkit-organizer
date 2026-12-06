#pragma once

#include "WaveformView.h"
#include <set>

// Comparateur : les fichiers d'un groupe empilés, ondes alignées sur la même échelle,
// écoute de chacun, valeurs qui diffèrent surlignées, et choix du son à garder.
class Comparator final : public juce::Component, private juce::ChangeListener
{
public:
    explicit Comparator (AppState&);
    ~Comparator() override;

    void setGroup (const dko::DuplicateGroup*);   // nullptr : rien à afficher
    void togglePlayback();                         // espace : passe au son suivant pendant la lecture
    void stopPlayback();

    std::function<void()> onDecision;             // après Garder / Garder tous / Plus tard

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Row final : public juce::Component
    {
        Row (Comparator&, int index);
        void paint (juce::Graphics&) override;
        void resized() override;

        Comparator& owner;
        int index;
        juce::TextButton letter, keepButton { "Garder" };
        WaveformView wave;
    };

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void clipLoaded (int index, std::shared_ptr<const AudioClip>);
    void layoutWaves();
    void play (int index, double seconds);
    void updateButtons();
    const dko::SoundInfo& sound (int index) const;
    juce::String specLine (int index, std::vector<std::pair<juce::Range<int>, bool>>& highlights) const;

    AppState& state;
    std::shared_ptr<const dko::ScanResults> results;
    std::unique_ptr<dko::DuplicateGroup> group;
    std::vector<std::shared_ptr<const AudioClip>> clips;
    juce::String chosenPath;
    int generation = 0;

    juce::OwnedArray<Row> rows;
    juce::Viewport viewport;
    juce::Component rowHolder;
    juce::TextButton keepButton, keepAllButton, laterButton { "Plus tard" }, resetButton { juce::String::fromUTF8 ("Revoir") };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Comparator)
};

// Page Doublons : la liste des groupes à gauche, le Comparateur à droite.
class DuplicatesPage final : public juce::Component,
                             private juce::ChangeListener,
                             private juce::ListBoxModel
{
public:
    explicit DuplicatesPage (AppState&);
    ~DuplicatesPage() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void visibilityChanged() override;

private:
    enum class Filter { all, exact, near, sameName };

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    int getNumRows() override                       { return (int) visible.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void selectedRowsChanged (int row) override;

    void applyFilters();
    void setFilter (Filter);
    void selectNextToCheck();
    void updateBulkBar();
    const dko::DuplicateGroup* groupAt (int row) const;

    AppState& state;
    std::shared_ptr<const dko::ScanResults> results;
    std::vector<int> visible;                       // indices des groupes affichés
    std::set<juce::String> checked;                 // clés des groupes cochés
    Filter filter = Filter::all;
    juce::String selectedKey;

    juce::TextButton chipAll, chipExact, chipNear, chipName;
    juce::ToggleButton onlyToCheck { juce::String::fromUTF8 ("À vérifier") };
    juce::TextEditor search;
    juce::ListBox list { "groupes", this };
    juce::TextButton checkAllButton { "Tout cocher" }, bulkButton { juce::String::fromUTF8 ("Valider la version conseillée") };
    juce::TextButton clearFiltersButton { "Effacer les filtres" };
    Comparator comparator;

    juce::Rectangle<int> leftPane, bulkBar, emptyArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DuplicatesPage)
};
