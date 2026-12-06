#pragma once

#include "Theme.h"
#include "../AppState.h"

// Page Accueil : grande bannière (bibliothèque propre), ce qui reste à traiter,
// quatre chiffres clés et les pochettes des dossiers suivis.
// Elle ne fait aucun calcul lourd : elle résume l'état et envoie vers les autres pages.
class HomePage final : public juce::Component, private juce::ChangeListener
{
public:
    explicit HomePage (AppState&);
    ~HomePage() override;

    enum class Target { folders, duplicates };
    std::function<void (Target)> onNavigate;

    void chooseFolder();

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;

private:
    struct Stats
    {
        int sounds = 0, groups = 0, unique = 0;
        int toCheck[3] = { 0, 0, 0 };      // identiques, quasi, même nom
        juce::int64 recoverable = 0;
    };

    struct Folder
    {
        juce::String path;
        int sounds = 0, duplicates = 0;
        bool missing = false, changed = false;
    };

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void update();
    void buildNebula();
    void paintHero (juce::Graphics&);
    void paintToDo (juce::Graphics&);
    void paintStats (juce::Graphics&);
    void paintFolders (juce::Graphics&);

    AppState& state;
    Stats stats;
    std::vector<Folder> folders;

    juce::TextButton mainButton, secondButton { "Voir les doublons" }, compareButton { "Comparer" };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Image nebula;

    juce::Rectangle<int> hero, toDo, statsRow, foldersHeader, foldersArea, seeAll;
    std::vector<juce::Rectangle<int>> covers;
    int hoveredCover = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HomePage)
};
