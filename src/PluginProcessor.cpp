#include "PluginProcessor.h"
#include "AppState.h"
#include "MainView.h"

PluginProcessor::PluginProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
}

PluginProcessor::~PluginProcessor() = default;

bool PluginProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void PluginProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    midi.clear();
    buffer.clear();
    preview.render (buffer, 0, buffer.getNumSamples());
}

AppState& PluginProcessor::getAppState()
{
    if (appState == nullptr)
        appState = std::make_unique<AppState> (preview);

    return *appState;
}

juce::AudioProcessorEditor* PluginProcessor::createEditor()
{
    return new MainView (*this);
}

// Point d'entrée exigé par JUCE pour créer le plugin.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PluginProcessor();
}
