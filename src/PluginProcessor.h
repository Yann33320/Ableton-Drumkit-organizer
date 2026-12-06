#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PreviewPlayer.h"

class AppState;

// Le plugin vu par Ableton. C'est un instrument : posé sur une piste MIDI, sa sortie
// audio sert à la préécoute des samples (et plus tard au séquenceur).
class PluginProcessor final : public juce::AudioProcessor
{
public:
    PluginProcessor();
    ~PluginProcessor() override;

    void prepareToPlay (double sampleRate, int) override   { preview.prepare (sampleRate); }
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

    PreviewPlayer& getPreview()   { return preview; }

    // L'état de l'outil (dossiers, scan, résultats) n'est créé qu'à la première ouverture
    // de la fenêtre : charger un projet Ableton reste instantané.
    AppState& getAppState();

private:
    PreviewPlayer preview;
    std::unique_ptr<AppState> appState;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginProcessor)
};
