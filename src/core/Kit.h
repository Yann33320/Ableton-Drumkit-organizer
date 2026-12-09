#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_data_structures/juce_data_structures.h>

// Le kit du séquenceur (Twinless 3.0) : pistes, réglages de chaque piste, patterns A, B, C…,
// ordre de lecture libre, accentuation, effets. Aucune dépendance à l'interface :
// la même structure est sauvegardée dans le projet Ableton, dans un fichier .twinless,
// sert à l'annulation (Ctrl/Cmd+Z) et est lue par le moteur audio.
namespace dko
{
struct Track
{
    int id = 0;                    // identifiant stable (ne change pas quand on réordonne)
    juce::String name;
    juce::String sample;           // chemin du son, vide = piste vide
    int category = 11;             // catégorie du son (couleur), voir Category::Id (catégories perso comprises)
    static constexpr int maxCategory = 19;   // Category::count - 1

    // 3.3.1 : sons empilés sur la piste (couches). Ils jouent en même temps que le son principal,
    // avec l'enveloppe, le filtre et les effets de la piste, et chacun garde son volume, son
    // panoramique, sa hauteur et son point de départ.
    struct Layer
    {
        juce::String sample;
        int category = 11;
        float level = 60.0f / 66.0f;   // même échelle que Track::level (0 dB par défaut)
        float pan = 0.0f;              // ajouté au pan de la piste
        float pitch = 0.0f;            // demi-tons, ajoutés à la hauteur de la piste
        float start = 0.0f;            // début du son (fraction de sa longueur), pour enlever un blanc
        bool mute = false;
    };
    static constexpr int maxLayers = 3;
    std::vector<Layer> layers;

    bool mute = false, solo = false;
    float level = 60.0f / 66.0f;   // 0..1, 0 dB par défaut (voir gainOf)
    float pan = 0.0f;              // -1 gauche .. +1 droite
    float attack = 0.0f;           // 0..1 → 0..100 ms
    float decay = 1.0f;            // 0..1, 1 = le son entier
    float curve = 0.5f;            // forme de la chute : 0 douce .. 1 sèche
    float pitch = 0.0f;            // demi-tons, -24..+24
    float detune = 0.0f;           // centièmes de demi-ton, -50..+50 (accordeur)
    float randomPan = 0.0f;        // 0..1 : chaque coup part au hasard autour du pan (comme « Ran>Pan »)

    // Enveloppe de hauteur (comme la « Pitch Env » d'un sampler) : la hauteur part de
    // +amount demi-tons et revient vers la note en suivant Attaque / Decay / Sustain / Release.
    struct PitchEnv
    {
        float amount = 0.0f;       // demi-tons, -48..+48 (0 = désactivée)
        float attack = 0.0f;       // ms, 0..2000 (montée de 0 à amount)
        float decay = 120.0f;      // ms, 1..5000 (de amount jusqu'au palier)
        float sustain = 0.0f;      // 0..1 (fraction de amount tenue)
        float release = 50.0f;     // ms, 1..5000 (après la fin de la note)
        bool isOn() const          { return std::abs (amount) > 0.001f; }
        // Valeur (0..1, fraction de amount) à un instant, note tenue ou relâchée depuis relSec.
        float valueAt (double seconds, double releasedAt = -1.0) const;
    } pitchEnv;

    // Son créé par la mutation : l'« ADN » (réglages du synthé de batterie), vide = sample normal.
    juce::String dna;
    float tone = 0.0f;             // -1 sourd .. +1 brillant
    float filter = 0.0f;           // -1 passe-bas .. 0 neutre .. +1 passe-haut
    int filterType = 0;            // circuit du filtre, voir FilterType
    float drive = 0.0f;            // 0..1 : saturation avant le filtre (volume compensé)
    float resonance = 0.2f;        // 0..1
    bool keepLow = true;           // garder le grave quand la résonance monte (passe-bas)
    int voices = 1;                // 3.3.1 : 1 par défaut. 1 = Mono (le coup précédent s'éteint en micro-fondu) .. 8

    // Accentuation propre à la piste : une valeur 0..1 par case, dessinée ou partie d'une forme.
    std::vector<float> accent = std::vector<float> (64, 1.0f);   // Kit::maxSteps valeurs
    float accentAmount = 0.0f;     // 0 : sans effet .. 1 : pleine profondeur
    bool accentOn = true;          // case « A » de la ligne : l'accentuation s'applique à cette piste
    int accentShape = -1;          // dernière forme choisie (-1 : dessinée à la main)
    int accentPeriod = 4;          // période des formes, en cases (2 = 1/8, 4 = 1/4, 8 = 1/2)
    float velSens = 0.5f;          // 0 : vélocité ignorée .. 1 : pleine
    bool reverse = false;
    int choke = 0;                 // groupe de coupure, 0 = aucun, 1..4
    float send1 = 0.0f, send2 = 0.0f;
    float swing = 0.0f;            // 0..1 : retard des doubles-croches paires (jusqu'à une demi-case)
    float nudge = 0.0f;            // -1..1 → -25..+25 ms
    int note = 36;                 // note MIDI qui déclenche la piste, et note des clips exportés
    int output = 0;                // 0 = sortie principale, n = sortie séparée n (1..16)

    int groove = 0;                // type de groove (voir grooveName) ; 100 + n = groove importé n
    juce::String grooveName;       // nom du groove importé (pour le retrouver si la liste change)

    // Édition du son (fenêtre « Édition du son ») : rien n'est jamais écrit dans le fichier.
    struct Edit
    {
        float start = 0.0f, end = 1.0f;          // début et fin du son (fractions de sa longueur)
        bool loop = false;                       // false : une fois ; true : boucle entre loopStart et loopEnd
        float loopStart = 0.5f, loopEnd = 1.0f;
        float fadeIn = 0.0f, fadeOut = 0.0f;     // millisecondes
        bool snap = false;                       // marqueurs calés sur les passages à zéro
        int stereo = 0;                          // 0 normal, 1 gauche ↔ droite, 2 mono
        bool invert = false;                     // inversion de phase
        float gain = 0.0f;                       // volume du son, en dB (-24..+12)
        bool isDefault() const;
    } edit;

    std::vector<std::vector<float>> steps;   // [pattern][case] = vélocité 0..1 (0 = vide)
    std::vector<std::vector<juce::int8>> rolls;   // [pattern][case] = roulement 1..4
    std::vector<std::vector<juce::int8>> tunes;   // [pattern][case] = hauteur du pas, demi-tons -24..+24

    float stepAt (int pattern, int step) const;
    int rollAt (int pattern, int step) const;
    int tuneAt (int pattern, int step) const;
    void setRoll (int pattern, int step, int roll);
    void setTune (int pattern, int step, int semitones);
    void fitPatterns (size_t numPatterns);   // garde steps, rolls et tunes à la même taille
    static float gainOf (float level);       // 0..1 → gain linéaire (-60 dB .. +6 dB)
};

// Circuits du filtre de piste (pensés pour les drums).
enum FilterType { filterSvf, filterMs2, filterDfm, filterPrd, filterDiode, filterOta, filterComb, numFilterTypes };
juce::String filterTypeName (int type);          // « SVF », « MS2 »…
juce::String filterTypeDescription (int type);   // une phrase

// Un groove importé d'Ableton (.agr) : pour chacune des 16 doubles-croches d'une mesure,
// le décalage (en cases) et la vélocité relative.
struct Groove
{
    juce::String name;
    std::array<float, 16> timing {};
    std::array<float, 16> velocity { { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 } };

    // Lit un fichier .agr (XML, compressé ou non). Faux si le fichier n'est pas un groove.
    static bool fromAgr (const juce::File&, Groove&);
    static bool fromAgrText (const juce::String& xml, const juce::String& name, Groove&);
};

struct Pattern
{
    int length = 16;               // nombre de cases
    bool triplet = false;          // 3.3.1 : grille ternaire (3 cases par temps au lieu de 4)
    int stepTicks() const          { return triplet ? 4 : 3; }   // durée d'une case en tics (12 par temps)

    // Passage binaire ↔ ternaire : la longueur s'adapte (16 → 12, 32 → 24…) et chaque coup
    // va sur la case la plus proche du même instant.
    static int convertedLength (int length, bool toTriplet);
};

struct Kit
{
    static constexpr int maxSteps = 64;
    static constexpr int maxTracks = 128;
    static constexpr int numOutputs = 16;        // sorties séparées « Piste 1..16 »
    static constexpr int defaultTracks = 8;      // validé par Yann

    juce::String name { "Nouveau kit" };
    double tempo = 120.0;
    bool sync = true;                            // suivre le tempo et la lecture d'Ableton
    int beatsPerBar = 4, beatUnit = 4;           // mesure (sert au regroupement des cases)

    std::vector<Pattern> patterns;               // A, B, C…
    std::vector<int> chain;                      // ordre de lecture (indices de patterns) ; vide = pattern affiché en boucle
    int editPattern = 0;                         // pattern affiché dans le séquenceur
    std::vector<Track> tracks;
    int nextId = 1;

    bool accentOn = true;                        // bouton général à gauche de la grille d'accentuation
                                                 // (les courbes sont propres à chaque piste)
    // Lecture : pattern affiché seul (même si un ordre de lecture existe), ou ordre de lecture
    // depuis la position chainStart. Le plugin prend le dessus sur la position d'Ableton.
    bool soloPattern = false;
    int chainStart = 0;

    std::vector<Groove> grooves;                 // grooves importés (.agr)
    float tuning = 440.0f;                       // référence de l'accordeur (La 4)

    // Types de groove intégrés : 0 Swing 16 … ; 100 + n = groove importé n.
    static constexpr int numBuiltInGrooves = 13;
    static juce::String builtInGrooveName (int type);
    juce::String grooveNameOf (int type) const;
    int importGroove (const Groove&);           // ajoute (ou remplace) un groove, renvoie son type (100 + n)

    // Décalage (en cases) et vélocité relative d'une case pour une piste : groove + décalage fin.
    struct Timing { double offset = 0.0; float velocity = 1.0f; };
    Timing timingOf (const Track&, juce::int64 absoluteStep, double bpm) const;

    struct Fx
    {
        juce::String path, name, state;          // plugin chargé (fichier, nom affiché, état en base64)
        float ret = 1.0f;                        // niveau de retour
        bool separate = false;                   // retour sur sa propre sortie (« FX 1 » / « FX 2 »)
    };
    std::array<Fx, 2> fx;

    // Kit de départ : 8 pistes vides nommées comme un kit classique, pattern A de 16 cases.
    static Kit makeDefault();

    // Lettres des patterns : A..Z, puis AA, AB…
    static juce::String patternName (int index);

    // Initiales d'une piste : « Kick 2 » → K2, « HH fermé » → HF, « Snare » → SN.
    static juce::String initials (const juce::String& name);

    // Ajouts et retraits qui gardent toutes les pistes cohérentes.
    Track& addTrack (const juce::String& name = {}, int category = 11);
    void removeTrack (int index);
    void moveTrack (int from, int to);
    int addPattern (int copyFrom = 0);           // copie du pattern A par défaut ; renvoie l'indice du nouveau
    void removePattern (int index);
    int indexOfTrack (int id) const;

    // Lecture : le temps est compté en tics (12 par temps : une double-croche = 3 tics,
    // une case ternaire = 4 tics), ce qui permet de mêler patterns binaires et ternaires.
    static constexpr int ticksPerBeat = 12;
    struct Position
    {
        int chainIndex = 0, pattern = 0, step = 0;
        int tickInStep = 0;                      // tics écoulés depuis le début de la case
        int stepTicks = 3;                       // durée de la case
    };
    juce::int64 totalTicks() const;              // longueur d'un tour complet de l'ordre de lecture
    Position locateTick (juce::int64 tick) const;
    int totalSteps() const;                      // en doubles-croches (patterns binaires)
    Position locate (juce::int64 absoluteStep) const   { return locateTick (absoluteStep * 3); }
    bool playsChain() const                      { return ! chain.empty() && ! soloPattern; }
    juce::int64 chainOffsetTicks() const;        // tics avant chainStart dans l'ordre de lecture
    void setTriplet (int pattern, bool on);      // grille ternaire ou binaire (longueur et coups adaptés)
    float accentAt (const Track&, int step) const;   // multiplicateur de vélocité (1 = sans effet)

    // Courbes d'accentuation de départ (modifiables ensuite à la main) : 0 plat, 1 sinus,
    // 2 triangle, 3 rampe montante, 4 rampe descendante. period = cases par cycle
    // (2 = croche 1/8, 4 = noire 1/4, 8 = blanche 1/2).
    static void applyAccentShape (Track&, int shape, int period);

    // Sauvegarde : projet Ableton, fichier .twinless, annulation.
    juce::ValueTree toTree() const;
    static Kit fromTree (const juce::ValueTree&);
    juce::String toXml() const;
    static bool fromXml (const juce::String&, Kit&);

    // Export d'une piste (ou de tout le kit si track < 0) en clip MIDI : l'ordre de lecture
    // complet (ou le pattern affiché si l'ordre est vide), accentuation et décalages compris.
    juce::MidiMessageSequence toMidi (int track) const;
    juce::MemoryBlock toMidiFile (int track) const;
};
} // namespace dko
