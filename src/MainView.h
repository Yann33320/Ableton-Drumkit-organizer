#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "ui/Theme.h"
#include "ui/LibraryPage.h"
#include "ui/DuplicatesPage.h"
#include "ui/SettingsPage.h"

class PluginProcessor;

// La fenêtre du plugin : barre latérale (logo + pages), en-tête avec Actualiser,
// bannière ambre quand les dossiers ont changé, et la page active.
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
    enum Page { library, duplicates, sorting, journal, settings, numPages };

    struct NavButton final : public juce::Button
    {
        NavButton (MainView&, Page, juce::String label);
        void paintButton (juce::Graphics&, bool over, bool down) override;

        MainView& owner;
        Page page;
    };

    // Page pas encore développée : un pad vide et ce qui arrive.
    struct ComingSoon final : public juce::Component
    {
        ComingSoon (juce::String t, juce::String x) : title (std::move (t)), text (std::move (x)) {}
        void paint (juce::Graphics&) override;
        juce::String title, text;
    };

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void showPage (Page);
    juce::String pageTitle (Page) const;

    theme::LookAndFeel lookAndFeel;
    AppState& state;
    Page current = library;

    juce::OwnedArray<NavButton> nav;
    juce::TextButton refreshButton { "Actualiser" };
    juce::TextButton bannerButton { "Actualiser" };

    LibraryPage libraryPage;
    DuplicatesPage duplicatesPage;
    ComingSoon sortPage, journalPage;
    SettingsPage settingsPage;
    juce::TooltipWindow tooltips { this, 600 };

    juce::Rectangle<int> sidebar, header, banner, content;
    float shownProgress = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainView)
};
