#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "core/Kit.h"
#include "core/TrackFilter.h"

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
    // 3.3.1 : sons empilés de chaque piste (même ordre que Track::layers ; nul = pas prêt).
    std::vector<std::vector<std::shared_ptr<const SampleData>>> layerSamples;
    bool anySolo = false;
};

// Moteur du séquenceur, appelé par le fil audio : calcule quelles cases tombent dans chaque
// bloc (tempo et lecture d'Ableton, ou lecture interne), joue jusqu'à 8 voix par piste
// (hauteur, enveloppe, tonalité, filtre avec drive, panoramique, groupes de coupure), et
// répartit le son entre la sortie principale, les sorties séparées et les deux envois d'effets.
// 3.3.1 : sons empilés (couches), patterns ternaires, et Stop coupe le son tout de suite.
// 3.2.1 : aucune coupure nette (pas de clic) : un coup coupé, un son changé, un groupe de
// coupure, Muet / Solo, un changement de niveau ou de filtre passent tous par un micro-fondu,
// et chaque son a un micro-fondu d'entrée et de sortie automatique.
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

    // Le pattern choisi (ou le départ de l'ordre de lecture) a changé : la lecture y saute
    // tout de suite, au même endroit dans la mesure (le plugin prend le dessus sur Ableton).
    void reanchor()                                { reanchorRequested = true; }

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
    juce::int64 getCurrentTick() const             { return currentTick.load(); }   // voir Kit::locateTick
    double getCurrentBpm() const                   { return currentBpm.load(); }
    double getHostBpm() const                      { return hostBpm.load(); }
    bool isHostPlaying() const                     { return hostPlaying.load(); }

    // Réglages des effets (retour, sortie séparée), lus par le fil audio du processeur.
    float getFxReturn (int k) const                { return fxReturn[(size_t) k].load(); }
    bool isFxSeparate (int k) const                { return fxSeparate[(size_t) k].load(); }

    // Témoin d'activité de chaque piste (déclenchée récemment), pour l'interface.
    float getActivity (int trackIndex) const;

    static constexpr int maxVoices = 8;           // réglage « Voix » d'une piste : 1 (Mono) .. 8
    static constexpr int maxSounds = 1 + dko::Track::maxLayers;   // son principal + couches
    static constexpr int voiceSlots = 32;          // voix de tous les sons de la piste, + celles qui s'éteignent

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
        float gl = 0.0f, gr = 0.0f;               // gains gauche / droite du bloc précédent (lissés)
        bool fresh = true;                        // premier bloc : pas de lissage des gains
        double declick = 0.0;                     // micro-fondu d'entrée (échantillons), plus long si le son ne part pas de zéro
        double from = 0.0, to = 0.0;              // début et fin dans le tampon lu (après inversion)
        double loopFrom = 0.0, loopTo = 0.0;      // boucle (si loop)
        bool loop = false;
        juce::uint32 order = 0;                   // ordre de départ (la plus ancienne s'éteint en premier)
        int layer = 0;                            // 0 : son principal ; 1.. : couche n
        float layerGain = 1.0f, layerPan = 0.0f;  // volume et pan propres à la couche
    };

    struct TrackState
    {
        std::array<Voice, voiceSlots> voices;
        dko::TrackFilter filter;
        float toneState[2] {};
        float gain = 0.0f, send[2] {};            // gains de sortie du bloc précédent (lissés)
        int tail = 0;                             // échantillons à traiter encore après la dernière voix (filtre, tonalité)
        bool fresh = true;
    };

    struct Event { int offset; float velocity; int tune; bool release; };

    void renderTrack (int index, const EngineSnapshot&, TrackState&, const Event* events, int numEvents,
                      const Outputs&, int at, int n) noexcept;
    void start (TrackState&, const EngineSnapshot&, int index, float velocity, int tune) noexcept;
    void startSound (TrackState&, const dko::Track&, const SampleData*, int layer, float velocity, int tune) noexcept;
    static const SampleData* soundOf (const EngineSnapshot&, int track, int layer) noexcept;
    juce::uint32 nextOrder = 0;
    bool wasRunning = false;
    juce::Random random;

    double rate = 44100.0;
    juce::SpinLock lock;
    std::shared_ptr<const EngineSnapshot> snapshot;
    std::unique_ptr<TrackState[]> states { new TrackState[(size_t) dko::Kit::maxTracks] };
    juce::AudioBuffer<float> trackBuffer { 2, chunk };

    std::atomic<bool> internalPlaying { false }, running { false }, hostPlaying { false };
    std::atomic<bool> restartInternal { false }, reanchorRequested { false };
    juce::int64 tickOrigin = 0;                   // tic absolu où commence le tour (début de lecture)
    double internalPpq = 0.0;
    std::atomic<juce::int64> currentTick { 0 };
    std::atomic<double> currentBpm { 120.0 }, hostBpm { 0.0 };
    std::array<std::atomic<float>, dko::Kit::maxTracks> activity {};
    std::array<std::atomic<float>, 2> fxReturn { { 1.0f, 1.0f } };
    std::array<std::atomic<bool>, 2> fxSeparate { { false, false } };

    juce::AbstractFifo triggerFifo { 64 };
    std::array<std::pair<int, float>, 64> triggers {};
};
