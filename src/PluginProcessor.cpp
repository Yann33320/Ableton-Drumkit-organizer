#include "PluginProcessor.h"
#include "AppState.h"
#include "MainView.h"

namespace
{
    constexpr int firstSeparateBus = 3;   // 0 principale, 1 FX 1, 2 FX 2, puis Piste 1..16

}

juce::AudioProcessor::BusesProperties PluginProcessor::makeBuses()
{
        auto b = juce::AudioProcessor::BusesProperties().withOutput ("Principale", juce::AudioChannelSet::stereo(), true)
                                                        .withOutput ("FX 1", juce::AudioChannelSet::stereo(), false)
                                                        .withOutput ("FX 2", juce::AudioChannelSet::stereo(), false);
        for (int i = 1; i <= dko::Kit::numOutputs; ++i)
            b = b.withOutput ("Piste " + juce::String (i), juce::AudioChannelSet::stereo(), false);
        return b;
}

PluginProcessor::PluginProcessor() : AudioProcessor (makeBuses())
{
    juce::addDefaultFormatsToManager (pluginFormats);
}

PluginProcessor::~PluginProcessor()
{
    alive->store (false);
    const juce::ScopedLock sl (effectLock);
    for (auto& e : effects)
        e.reset();
}

bool PluginProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.inputBuses.size() > 0 && ! layouts.getMainInputChannelSet().isDisabled())
        return false;

    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    // Sorties auxiliaires : stéréo ou désactivées.
    for (int i = 1; i < layouts.outputBuses.size(); ++i)
    {
        const auto& set = layouts.outputBuses.getReference (i);
        if (! set.isDisabled() && set != juce::AudioChannelSet::stereo())
            return false;
    }
    return true;
}

void PluginProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    currentBlock = juce::jmax (32, samplesPerBlock);
    preview.prepare (currentRate);
    engine.prepare (currentRate);

    const juce::ScopedLock sl (effectLock);
    for (size_t k = 0; k < 2; ++k)
    {
        sendBuffers[k].setSize (2, currentBlock);
        if (auto& fx = effects[k])
        {
            fx->setRateAndBufferSizeDetails (currentRate, currentBlock);
            fx->prepareToPlay (currentRate, currentBlock);
            effectBuffers[k].setSize (juce::jmax (2, fx->getTotalNumInputChannels(), fx->getTotalNumOutputChannels()), currentBlock);
        }
    }
}

void PluginProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    const auto n = buffer.getNumSamples();

    auto main = getBusBuffer (buffer, false, 0);
    std::array<juce::AudioBuffer<float>, firstSeparateBus + dko::Kit::numOutputs> aux;
    std::array<bool, firstSeparateBus + dko::Kit::numOutputs> auxOn {};

    for (int b = 1; b < getBusCount (false) && b < (int) aux.size(); ++b)
        if (auto* bus = getBus (false, b); bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() > 0)
        {
            aux[(size_t) b] = getBusBuffer (buffer, false, b);
            auxOn[(size_t) b] = true;
        }

    SequencerEngine::Outputs out;
    out.main = &main;
    for (int i = 0; i < dko::Kit::numOutputs; ++i)
        if (auxOn[(size_t) (firstSeparateBus + i)])
            out.separate[(size_t) i] = &aux[(size_t) (firstSeparateBus + i)];

    for (size_t k = 0; k < 2; ++k)
    {
        if (sendBuffers[k].getNumSamples() < n)
            sendBuffers[k].setSize (2, n, false, false, true);   // seulement si Ableton dépasse la taille annoncée
        sendBuffers[k].clear();
        out.sends[k] = &sendBuffers[k];
    }

    SequencerEngine::Host host;
    if (auto* ph = getPlayHead())
        if (const auto pos = ph->getPosition())
        {
            host.playing = pos->getIsPlaying();
            host.ppq = pos->getPpqPosition().orFallback (0.0);
            host.bpm = pos->getBpm().orFallback (0.0);
        }

    engine.render (out, n, host, midi);
    midi.clear();
    preview.render (main, 0, n);

    // Effets : chaque envoi passe dans son plugin, puis revient sur la sortie principale
    // (ou sur la sortie « FX 1 » / « FX 2 » si elle est choisie et activée dans Ableton).
    const juce::ScopedTryLock sl (effectLock);
    if (! sl.isLocked())
        return;

    for (size_t k = 0; k < 2; ++k)
    {
        auto* fx = effects[k].get();
        if (fx == nullptr)
            continue;

        auto& fb = effectBuffers[k];
        if (fb.getNumSamples() < n)
            continue;

        juce::AudioBuffer<float> work (fb.getArrayOfWritePointers(), fb.getNumChannels(), n);
        work.clear();
        work.copyFrom (0, 0, sendBuffers[k], 0, 0, n);
        work.copyFrom (1, 0, sendBuffers[k], 1, 0, n);

        juce::MidiBuffer none;
        fx->processBlock (work, none);

        const auto gain = engine.getFxReturn ((int) k);
        auto& dest = engine.isFxSeparate ((int) k) && auxOn[1 + k] ? aux[1 + k] : main;
        for (int ch = 0; ch < dest.getNumChannels(); ++ch)
            dest.addFrom (ch, 0, work, juce::jmin (ch, work.getNumChannels() - 1), 0, n, gain);
    }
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

//==============================================================================
void PluginProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    // Copie du kit lue par le moteur : sûre quel que soit le fil qui sauvegarde.
    auto snap = engine.getSnapshot();
    auto kit = snap != nullptr ? snap->kit : dko::Kit::makeDefault();

    {
        const juce::ScopedLock sl (effectLock);
        for (int k = 0; k < 2; ++k)
            if (effects[(size_t) k] != nullptr)
                kit.fx[(size_t) k].state = effectState (k);
    }

    auto tree = kit.toTree();
    tree.setProperty ("editorWidth", editorWidth, nullptr);
    if (auto xml = tree.createXml())
        copyXmlToBinary (*xml, dest);
}

void PluginProcessor::setStateInformation (const void* data, int size)
{
    const auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName ("TwinlessKit"))
        return;

    const auto text = xml->toString();
    if (juce::MessageManager::existsAndIsCurrentThread())
    {
        applyState (text);
        return;
    }

    auto flag = alive;
    juce::MessageManager::callAsync ([this, flag, text] { if (flag->load()) applyState (text); });
}

void PluginProcessor::applyState (const juce::String& text)
{
    dko::Kit kit;
    if (! dko::Kit::fromXml (text, kit))
        return;

    if (const auto xml = juce::parseXML (text))
        editorWidth = xml->getIntAttribute ("editorWidth", 0);

    kitModel.replace (kit, false);
    syncEffectsFromKit();
}

//==============================================================================
juce::String PluginProcessor::loadEffect (int slot, const juce::File& file, const juce::String& base64State)
{
    if (! juce::isPositiveAndBelow (slot, 2))
        return "?";

    juce::OwnedArray<juce::PluginDescription> found;
    for (auto* format : pluginFormats.getFormats())
        if (format->fileMightContainThisPluginType (file.getFullPathName()))
            format->findAllTypesForFile (found, file.getFullPathName());

    if (found.isEmpty())
        return juce::String::fromUTF8 ("Ce fichier n'est pas un plugin VST3 ou AU lisible.");

    juce::String error;
    auto instance = pluginFormats.createPluginInstance (*found[0], currentRate, currentBlock, error);
    if (instance == nullptr)
        return error.isNotEmpty() ? error : juce::String::fromUTF8 ("Le plugin n'a pas pu être ouvert.");

    // Entrée et sortie principales en stéréo si le plugin l'accepte.
    auto layout = instance->getBusesLayout();
    if (! layout.inputBuses.isEmpty())  layout.inputBuses.getReference (0) = juce::AudioChannelSet::stereo();
    if (! layout.outputBuses.isEmpty()) layout.outputBuses.getReference (0) = juce::AudioChannelSet::stereo();
    instance->setBusesLayout (layout);

    if (base64State.isNotEmpty())
    {
        juce::MemoryBlock state;
        if (state.fromBase64Encoding (base64State))
            instance->setStateInformation (state.getData(), (int) state.getSize());
    }

    instance->setRateAndBufferSizeDetails (currentRate, currentBlock);
    instance->prepareToPlay (currentRate, currentBlock);

    juce::AudioBuffer<float> buffer (juce::jmax (2, instance->getTotalNumInputChannels(), instance->getTotalNumOutputChannels()), currentBlock);
    const auto name = instance->getName();

    std::unique_ptr<juce::AudioPluginInstance> old;
    {
        const juce::ScopedLock sl (effectLock);
        old = std::exchange (effects[(size_t) slot], std::move (instance));
        std::swap (effectBuffers[(size_t) slot], buffer);
        effectPaths[(size_t) slot] = file.getFullPathName();
    }
    old.reset();   // hors du verrou, sur le fil de l'interface

    // Le kit retient le plugin (sans créer de point d'annulation).
    if (kitModel.get().fx[(size_t) slot].path != file.getFullPathName() || kitModel.get().fx[(size_t) slot].name != name)
        kitModel.editQuiet ([slot, file, name] (dko::Kit& k)
        {
            k.fx[(size_t) slot].path = file.getFullPathName();
            k.fx[(size_t) slot].name = name;
        });
    return {};
}

void PluginProcessor::removeEffect (int slot)
{
    if (! juce::isPositiveAndBelow (slot, 2))
        return;

    std::unique_ptr<juce::AudioPluginInstance> old;
    {
        const juce::ScopedLock sl (effectLock);
        old = std::move (effects[(size_t) slot]);
        effectPaths[(size_t) slot] = {};
    }
    old.reset();

    if (kitModel.get().fx[(size_t) slot].path.isNotEmpty())
        kitModel.edit ([slot] (dko::Kit& k) { k.fx[(size_t) slot].path = {}; k.fx[(size_t) slot].name = {}; k.fx[(size_t) slot].state = {}; });
}

juce::String PluginProcessor::effectState (int slot) const
{
    if (auto* fx = getEffect (slot))
    {
        juce::MemoryBlock state;
        fx->getStateInformation (state);
        return state.toBase64Encoding();
    }
    return {};
}

void PluginProcessor::syncEffectsFromKit()
{
    for (int k = 0; k < 2; ++k)
    {
        const auto fx = kitModel.get().fx[(size_t) k];
        if (fx.path.isEmpty())
        {
            if (effects[(size_t) k] != nullptr)
            {
                const juce::ScopedLock sl (effectLock);
                effects[(size_t) k].reset();
                effectPaths[(size_t) k] = {};
            }
        }
        else if (fx.path != effectPaths[(size_t) k] || fx.state.isNotEmpty())
        {
            if (juce::File (fx.path).exists())
                loadEffect (k, juce::File (fx.path), fx.state);
        }
    }
}

// Point d'entrée exigé par JUCE pour créer le plugin.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PluginProcessor();
}
