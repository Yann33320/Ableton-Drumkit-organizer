#include "MainView.h"
#include "PluginProcessor.h"

namespace
{
    const auto background = juce::Colour (0xff1e1f22);
    const auto panel      = juce::Colour (0xff2a2b30);
    const auto textColour = juce::Colour (0xffe8e8ea);
    const auto quiet      = juce::Colour (0xff9a9ba1);
    constexpr int headerHeight = 48;
}

MainView::MainView (PluginProcessor& p)
    : AudioProcessorEditor (p)
{
    tabs.addTab (juce::String::fromUTF8 ("Doublons"), panel, &duplicatesTab, false);
    tabs.addTab (juce::String::fromUTF8 ("Tri"),      panel, &sortTab,       false);
    tabs.addTab (juce::String::fromUTF8 ("Journal"),  panel, &journalTab,    false);
    tabs.addTab (juce::String::fromUTF8 ("Réglages"), panel, &settingsTab,   false);
    addAndMakeVisible (tabs);

    updateStatus.setText ("v" + juce::String (JucePlugin_VersionString), juce::dontSendNotification);
    updateStatus.setColour (juce::Label::textColourId, quiet);
    updateStatus.setFont (juce::FontOptions (13.0f));
    updateStatus.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (updateStatus);

    updateButton.setButtonText (juce::String::fromUTF8 ("Vérifier les mises à jour"));
    updateButton.onClick = [this]
    {
        if (downloadedUpdate.existsAsFile())
            downloadedUpdate.revealToUser();
        else if (updateButton.getProperties()["canDownload"])
            updateChecker.downloadUpdate();
        else
            updateChecker.checkForUpdate();
    };
    addAndMakeVisible (updateButton);

    updateChecker.onStatusChanged = [this] (const UpdateChecker::Status& s) { showUpdateStatus (s); };

    setResizable (true, true);
    setResizeLimits (640, 420, 1600, 1200);
    setSize (900, 600);
}

void MainView::paint (juce::Graphics& g)
{
    g.fillAll (background);

    auto header = getLocalBounds().removeFromTop (headerHeight).reduced (16, 0);

    g.setColour (textColour);
    g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    g.drawText ("Drumkit Organizer", header, juce::Justification::centredLeft);
}

void MainView::resized()
{
    auto header = getLocalBounds().removeFromTop (headerHeight).reduced (16, 10);
    updateButton.setBounds (header.removeFromRight (190));
    header.removeFromRight (8);
    updateStatus.setBounds (header.withTrimmedLeft (200));

    tabs.setBounds (getLocalBounds().withTrimmedTop (headerHeight).reduced (8));
}

void MainView::Placeholder::paint (juce::Graphics& g)
{
    g.setColour (quiet);
    g.setFont (juce::FontOptions (15.0f));
    g.drawText (text, getLocalBounds(), juce::Justification::centred);
}

void MainView::showUpdateStatus (const UpdateChecker::Status& s)
{
    using State = UpdateChecker::State;
    const auto version = "v" + juce::String (JucePlugin_VersionString);

    updateStatus.setText (version + "  " + juce::String::fromUTF8 ("·") + "  " + s.message, juce::dontSendNotification);

    const auto busy = s.state == State::checking || s.state == State::downloading;
    updateButton.setEnabled (! busy);
    updateButton.getProperties().set ("canDownload", s.state == State::available);

    if (s.state == State::available)
        updateButton.setButtonText (juce::String::fromUTF8 ("Télécharger v") + s.latestVersion);
    else if (s.state == State::downloaded)
    {
        downloadedUpdate = s.downloadedFile;
        downloadedUpdate.revealToUser();
        updateButton.setButtonText (juce::String::fromUTF8 ("Afficher le fichier"));
        updateStatus.setText (juce::String::fromUTF8 ("Téléchargé. Fermez Ableton puis installez (voir le guide)."), juce::dontSendNotification);
    }
    else if (! busy)
        updateButton.setButtonText (juce::String::fromUTF8 ("Vérifier les mises à jour"));
}
