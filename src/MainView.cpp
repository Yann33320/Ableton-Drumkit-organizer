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

    g.setColour (quiet);
    g.setFont (juce::FontOptions (13.0f));
    g.drawText ("v" + juce::String (JucePlugin_VersionString), header, juce::Justification::centredRight);
}

void MainView::resized()
{
    tabs.setBounds (getLocalBounds().withTrimmedTop (headerHeight).reduced (8));
}

void MainView::Placeholder::paint (juce::Graphics& g)
{
    g.setColour (quiet);
    g.setFont (juce::FontOptions (15.0f));
    g.drawText (text, getLocalBounds(), juce::Justification::centred);
}
