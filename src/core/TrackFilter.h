#pragma once

#include <juce_dsp/juce_dsp.h>

// Filtre d'une piste du séquenceur (Twinless 3.2.1) : Drive (saturation avant le filtre,
// volume compensé) puis un des circuits SVF, MS2, DFM, PRD (ladder), Diode, OTA ou Comb (peigne), en passe-bas
// ou passe-haut. La partie qui sature tourne en suréchantillonnage 2x (moins de repliement
// sur les hats). Aucun changement ne coupe le son d'un coup : fréquence, drive et résonance
// glissent, et un changement de mode ou de circuit passe par un micro-fondu (pas de clic).
namespace dko
{
class TrackFilter
{
public:
    struct Settings
    {
        float amount = 0.0f;      // -1 passe-bas .. 0 neutre .. +1 passe-haut (comme Track::filter)
        int type = 0;             // FilterType
        float drive = 0.0f;       // 0..1
        float resonance = 0.2f;   // 0..1
        bool keepLow = true;
    };

    void prepare (double sampleRate, int maxBlock);
    void reset();

    // Traite un bloc stéréo en place. Sans effet (et sans calcul) quand tout est neutre.
    void process (float* left, float* right, int numSamples, const Settings&) noexcept;

    bool isActive() const noexcept   { return current.active || wet > 0.0f; }

    // Fréquence de coupure (Hz) d'un réglage de filtre (même échelle que l'ancien filtre).
    static float cutoffOf (float amount) noexcept;

private:
    struct Key
    {
        bool active = false;
        int mode = 0, type = 0;          // mode -1 passe-bas, +1 passe-haut, 0 drive seul
        bool operator== (const Key& o) const noexcept { return active == o.active && (! active || (mode == o.mode && type == o.type)); }
        bool operator!= (const Key& o) const noexcept { return ! (*this == o); }
    };

    struct Channel
    {
        float s1 = 0.0f, s2 = 0.0f;      // états du SVF
        float st[4] {};                  // étages de l'échelle
        float last = 0.0f;               // dernière sortie (réinjection)
        std::vector<float> comb;         // retard du filtre en peigne
        int combPos = 0;
    };

    float runSample (Channel&, float x) noexcept;
    void clearStates() noexcept;

    double rate = 44100.0;
    juce::dsp::Oversampling<float> oversampler { 2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false };
    juce::HeapBlock<float> dryL, dryR;
    int maxBlock = 0;

    Key current, wanted;
    float wet = 0.0f;                    // 0 : son d'origine .. 1 : son filtré
    float wetStep = 0.0f;
    std::array<Channel, 2> ch;

    // Valeurs lissées (par échantillon suréchantillonné).
    float cutoff = 1000.0f, drive = 0.0f, resonance = 0.2f;
    bool keepLow = true;
    float g = 0.1f;                      // coefficient des filtres (tan)
    float combDelay = 100.0f;            // peigne : retard en échantillons suréchantillonnés
    int combSize = 0;
    int coeffCounter = 0;
    bool first = true;
};
} // namespace dko
