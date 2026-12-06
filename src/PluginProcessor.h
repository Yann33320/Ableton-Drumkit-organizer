#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PreviewPlayer.h"
#include "SequencerEngine.h"
#include "KitModel.h"

class AppState;

// Le plugin vu par Ableton. C'est un instrument : sa sortie principale reçoit le séquenceur
// et la préécoute ; sorties séparées « FX 1 », « FX 2 » et « Piste 1..16 » au choix dans Ableton.
// Les envois FX 1 et FX 2 peuvent passer par un plugin d'effet chargé par l'utilisateur.
class PluginProcessor final : public juce::AudioProcessor
{
public:
    PluginProcessor();
    ~PluginProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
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

    // Le kit (pistes, patterns, effets) est gardé dans le projet Ableton.
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    PreviewPlayer& getPreview()     { return preview; }
    SequencerEngine& getEngine()    { return engine; }
    KitModel& getKit()              { return kitModel; }

    // L'état de l'outil (dossiers, scan, résultats) n'est créé qu'à la première ouverture
    // de la fenêtre : charger un projet Ableton reste instantané.
    AppState& getAppState();

    //==========================================================================
    // Effets chargés sur FX 1 et FX 2 (fil de l'interface).
    juce::String loadEffect (int slot, const juce::File&, const juce::String& base64State = {});
    void removeEffect (int slot);
    juce::AudioPluginInstance* getEffect (int slot) const   { return juce::isPositiveAndBelow (slot, 2) ? effects[(size_t) slot].get() : nullptr; }
    juce::String effectState (int slot) const;              // base64, vide sans effet
    void syncEffectsFromKit();                              // après le chargement d'un kit ou d'un projet

    // Taille de la fenêtre, gardée pour la prochaine ouverture.
    int editorWidth = 0;

private:
    static BusesProperties makeBuses();
    void applyState (const juce::String& xml);

    PreviewPlayer preview;
    SequencerEngine engine;
    KitModel kitModel { engine };
    std::unique_ptr<AppState> appState;

    juce::AudioPluginFormatManager pluginFormats;
    juce::CriticalSection effectLock;
    std::array<std::unique_ptr<juce::AudioPluginInstance>, 2> effects;
    std::array<juce::String, 2> effectPaths;
    std::array<juce::AudioBuffer<float>, 2> sendBuffers, effectBuffers;
    double currentRate = 44100.0;
    int currentBlock = 512;

    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginProcessor)
};
