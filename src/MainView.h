#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "ui/Theme.h"
#include "ui/HomePage.h"
#include "ui/LibraryPage.h"
#include "ui/DuplicatesPage.h"
#include "ui/SettingsPage.h"
#include "ui/SortPage.h"
#include "ui/MapPage.h"
#include "ui/JournalPage.h"
#include "ui/CreateLibraryPanel.h"

class PluginProcessor;

// La fenêtre du plugin : barre latérale (logo, pages, encart « Bibliothèque propre »),
// barre du haut avec Actualiser, en-tête de page, bannière quand les dossiers ont changé, et la page active.
// Elle n'effectue aucun calcul : elle affiche et transmet les choix (voir le document technique).
class MainView final : public juce::AudioProcessorEditor,
                       private juce::ChangeListener,
                       private juce::Timer
{
public:
    explicit MainView (PluginProcessor&);
    ~MainView() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    enum Page { home, library, duplicates, sorting, soundMap, journal, settings, numPages };

    struct NavButton final : public juce::Button
    {
        NavButton (MainView&, Page, juce::String label);
        void paintButton (juce::Graphics&, bool over, bool down) override;

        MainView& owner;
        Page page;
    };

    struct RoundButton final : public juce::Button
    {
        explicit RoundButton (int i) : juce::Button ({}), icon (i) {}
        void paintButton (juce::Graphics&, bool over, bool down) override;
        int icon;
    };

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void showPage (Page);
    juce::String pageTitle (Page) const;
    juce::String overline() const;

    theme::LookAndFeel lookAndFeel;
    AppState& state;
    Page current = home;

    juce::OwnedArray<NavButton> nav;
    RoundButton refreshButton { 7 };
    juce::TextButton bannerButton { "Actualiser" };
    juce::TextButton addFolderButton { "+  Ajouter un dossier" };
    juce::TextButton createNowButton { juce::String::fromUTF8 ("Créer maintenant") };

    HomePage homePage;
    LibraryPage libraryPage;
    DuplicatesPage duplicatesPage;
    SortPage sortPage;
    MapPage mapPage;
    JournalPage journalPage;
    SettingsPage settingsPage;
    CreateLibraryPanel createPanel;
    juce::TooltipWindow tooltips { this, 600 };

    juce::Rectangle<int> sidebar, topBar, header, banner, content, helpCard;
    float shownProgress = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainView)
};
