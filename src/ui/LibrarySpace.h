#pragma once

#include "Theme.h"
#include "HomePage.h"
#include "LibraryPage.h"
#include "DuplicatesPage.h"
#include "SettingsPage.h"
#include "SortPage.h"
#include "JournalPage.h"

// L'espace « Bibliothèque » (bouton en haut à droite) : tout le travail de rangement.
// Barre latérale (Vue d'ensemble, Dossiers, Doublons, Tri, Journal, Réglages, encart
// « Bibliothèque propre »), en-tête de page avec Actualiser, bannière quand les dossiers
// ont changé, et la page active. N'effectue aucun calcul : affiche et transmet les choix.
class LibrarySpace final : public juce::Component,
                           private juce::ChangeListener,
                           private juce::Timer
{
public:
    explicit LibrarySpace (AppState&);
    ~LibrarySpace() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int sidebarWidth = 228;
    int reservedBottom = 0;                  // place laissée en bas de la barre de gauche (panneau d'aide)

    enum Page { home, library, duplicates, sorting, journal, settings, numPages };
    void showPage (Page);
    Page currentPage() const                      { return current; }

    SettingsPage& getSettingsPage()               { return settingsPage; }

private:

    struct NavButton final : public juce::Button
    {
        NavButton (LibrarySpace&, Page, juce::String label);
        void paintButton (juce::Graphics&, bool over, bool down) override;

        LibrarySpace& owner;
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
    juce::String pageTitle (Page) const;
    juce::String overline() const;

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
    JournalPage journalPage;
    SettingsPage settingsPage;

    juce::Rectangle<int> sidebar, header, banner, content, helpCard;
    float shownProgress = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LibrarySpace)
};
