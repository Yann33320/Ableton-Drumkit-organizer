#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "core/Kit.h"

// Le son d'une piste, tel que lu dans le fichier (au plus 60 s, 2 canaux), et sa version inversée.
struct SampleData
{
    juce::AudioBuffer<float> forward, reversed;
    double rate = 44100.0;
};

// Ce que lit le moteur audio : une copie figée du kit et les sons de ses pistes (même ordre).
// Remplacée en bloc à chaque modification ; jamais modifiée une fois publiée.
struct EngineSnapshot
{
    dko::Kit kit;
    std::vector<std::shared_ptr<const SampleData>> samples;
    bool anySolo = false;
};

// Moteur du séquenceur, appelé par le fil audio : calcule quelles cases tombent dans chaque
// bloc (tempo et lecture d'Ableton, ou lecture interne), joue une voix par piste
// (hauteur, enveloppe, tonalité, filtre, panoramique, groupes de coupure), et répartit
// le son entre la sortie principale, les sorties séparées et les deux envois d'effets.
class SequencerEngine
{
public:
    static constexpr int chunk = 256;             // le travail se fait par morceaux de 256 échantillons

    void prepare (double sampleRate);
    void setSnapshot (std::shared_ptr<const EngineSnapshot>);   // fil de l'interface
    std::shared_ptr<const EngineSnapshot> getSnapshot() const;

    // Lecture interne (bouton Play du plugin).
    void setInternalPlaying (bool);
    bool isInternalPlaying() const                 { return internalPlaying.load(); }

    // Écoute d'une piste depuis l'interface (clic sur un pad ou une case).
    void trigger (int trackIndex, float velocity);
    void release (int trackIndex)                  { trigger (trackIndex, -1.0f); }   // fin de la boucle

    struct Host { bool playing = false; double ppq = 0.0, bpm = 0.0; };

    struct Outputs
    {
        juce::AudioBuffer<float>* main = nullptr;
        std::array<juce::AudioBuffer<float>*, dko::Kit::numOutputs> separate {};   // nul = sortie désactivée
        juce::AudioBuffer<float>* sends[2] {};                                       // 2 canaux, effacés par l'appelant
    };

    void render (const Outputs&, int numSamples, const Host&, const juce::MidiBuffer&) noexcept;

    // Pour l'affichage : lecture en cours ? case absolue jouée, tempo réel.
    bool isRunning() const                         { return running.load(); }
    juce::int64 getCurrentStep() const             { return currentStep.load(); }
    double getCurrentBpm() const                   { return currentBpm.load(); }
    double getHostBpm() const                      { return hostBpm.load(); }
    bool isHostPlaying() const                     { return hostPlaying.load(); }

    // Réglages des effets (retour, sortie séparée), lus par le fil audio du processeur.
    float getFxReturn (int k) const                { return fxReturn[(size_t) k].load(); }
    bool isFxSeparate (int k) const                { return fxSeparate[(size_t) k].load(); }

    // Témoin d'activité de chaque piste (déclenchée récemment), pour l'interface.
    float getActivity (int trackIndex) const;

private:
    struct Voice
    {
        const SampleData* data = nullptr;
        double pos = 0.0;
        juce::int64 age = 0;
        float velocity = 1.0f, fade = 1.0f;
        bool active = false, fading = false, reversed = false, released = false;
        double ratio = 1.0;                       // pas de lecture (hauteur + fréquence du fichier)
        double envRatio = 1.0;                    // multiplicateur de l'enveloppe de hauteur (recalculé tous les 16 éch.)
        juce::int64 releasedAge = -1;             // âge au relâchement (enveloppe de hauteur)
        float panOffset = 0.0f;                   // décalage tiré au hasard (pan aléatoire)
        double from = 0.0, to = 0.0;              // début et fin dans le tampon lu (après inversion)
        double loopFrom = 0.0, loopTo = 0.0;      // boucle (si loop)
        bool loop = false;
        juce::dsp::StateVariableTPTFilter<float> filter;
        int filterMode = 0;                       // 0 aucun, -1 passe-bas, +1 passe-haut
        float toneState[2] {};
    };

    struct Event { int offset; float velocity; int tune; bool release; };

    void renderTrack (int index, const EngineSnapshot&, Voice&, const Event* events, int numEvents,
                      const Outputs&, int at, int n) noexcept;
    void start (Voice&, const EngineSnapshot&, int index, float velocity, int tune) noexcept;
    bool wasRunning = false;
    juce::Random random;

    double rate = 44100.0;
    juce::SpinLock lock;
    std::shared_ptr<const EngineSnapshot> snapshot;
    std::array<Voice, dko::Kit::maxTracks> voices;
    juce::AudioBuffer<float> trackBuffer { 2, chunk };

    std::atomic<bool> internalPlaying { false }, running { false }, hostPlaying { false };
    std::atomic<bool> restartInternal { false };
    double internalPpq = 0.0;
    std::atomic<juce::int64> currentStep { 0 };
    std::atomic<double> currentBpm { 120.0 }, hostBpm { 0.0 };
    std::array<std::atomic<float>, dko::Kit::maxTracks> activity {};
    std::array<std::atomic<float>, 2> fxReturn { { 1.0f, 1.0f } };
    std::array<std::atomic<bool>, 2> fxSeparate { { false, false } };

    juce::AbstractFifo triggerFifo { 64 };
    std::array<std::pair<int, float>, 64> triggers {};
};
