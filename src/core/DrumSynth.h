#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

// Synthé de batterie de la fonction « Muter » (Twinless 3.1.1), sans IA :
// - un son est décrit par son « ADN » : une vingtaine de réglages simples (note, glissement,
//   chute, saturation, couche « knock », clic, bruit filtré, salves façon clap) ;
// - measure() refait un son existant avec ce synthé (la « graine ») : mesures directes,
//   puis petite recherche qui rapproche le son créé de l'original à l'oreille ;
// - mutate() crée des variantes : chaque intensité vise un écart ENTENDU (même mesure
//   pour tous les instruments), dans des directions propres à chaque famille, et les
//   variantes gardées sont différentes entre elles. Les réglages verrouillés ne bougent pas.
// Le glissement de hauteur (départ et durée) est seulement mesuré, jamais modifié.
namespace dko::synth
{
enum Param
{
    note,          // Hz
    glide,         // départ du glissement (rapport - 1)        — mesuré, fixe
    glideTime,     // durée du glissement (s)                    — mesurée, fixe
    body,          // niveau du corps (0..1)
    bodyDecay,     // chute du corps (s)
    length,        // arrêt du corps (s)
    drive,         // saturation (0..1,5)
    asym,          // asymétrie de la saturation (0..0,6)
    clipType,      // type : 0 douce .. 1 dure .. 2 repli
    knock,         // couche « knock » medium (0..3)
    knockDecay,    // chute du knock (s)
    click,         // clic d'attaque (0..1)
    noise,         // niveau du bruit (0..1)
    noiseDecay,    // chute du bruit (s)
    noiseFreq,     // couleur du bruit (Hz)
    noiseWidth,    // largeur du bruit (0 étroit .. 1 large)
    bursts,        // salves façon clap (0..1)
    numParams
};

enum Group { groupPitch, groupEnvelope, groupColour, groupLevels, groupFixed };

struct ParamInfo
{
    const char* label;   // libellé affiché (UTF-8)
    float min, max;
    bool log;
    Group group;
};

const ParamInfo& info (int param);

// Familles : chacune a ses axes de mutation (ce qui s'entend vraiment sur cet instrument).
enum class Family { kick, snare, clap, hat, bass808, tom, perc };
Family familyOf (int category);
juce::String familyName (Family);

struct Dna
{
    Family family = Family::perc;
    std::array<float, numParams> v {};

    float get (int p) const          { return v[(size_t) p]; }
    void set (int p, float value);   // borné à la plage du réglage

    // Valeur normalisée 0..1 (échelle log pour les durées et fréquences), utilisée pour muter.
    float norm (int p) const;
    void setNorm (int p, float u);

    juce::String toString() const;                    // sauvegardé dans le kit (Track::dna)
    static bool fromString (const juce::String&, Dna&);
    static Dna defaults (Family);
};

constexpr double renderRate = 44100.0;

// Son créé (mono, 44,1 kHz), volume réglé pour une écoute comparable (même niveau perçu).
juce::AudioBuffer<float> render (const Dna&, juce::uint32 noiseSeed = 1);

// « Portrait » à l'oreille : énergie par bande × temps (même idée que la Carte), et écart entre deux.
std::vector<float> portrait (const juce::AudioBuffer<float>&, double rate);
float distance (const std::vector<float>& a, const std::vector<float>& b);

// Refait un son existant avec le synthé (graine). shouldStop peut interrompre (fermeture).
Dna measure (const juce::AudioBuffer<float>&, double rate, Family, const std::function<bool()>& shouldStop = {});

// Variantes : intensité 1..10, locked[p] = réglage verrouillé. Reproductible (même graine,
// même intensité, même numéro de génération → mêmes variantes).
std::vector<Dna> mutate (const Dna& seed, int intensity, int count, const std::array<bool, numParams>& locked,
                         juce::uint32 generation, const std::function<bool()>& shouldStop = {});

// Écart entendu visé pour une intensité.
float targetDistance (int intensity);

// Écrit le son créé en WAV 24 bits.
bool writeWav (const juce::AudioBuffer<float>&, double rate, const juce::File&);
} // namespace dko::synth
