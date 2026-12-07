#pragma once

#include "Widgets.h"
#include "../KitModel.h"

class AppState;

// Fenêtre « Édition du son » d'une piste (clic sur sa forme d'onde), avec notre propre look :
// - forme d'onde avec marqueurs de début et de fin, et de boucle (lecture comme un sampler :
//   le son part du marqueur de début, puis répète la boucle tant que la note est tenue) ;
// - règle en millisecondes, barre d'ensemble pour zoomer et se déplacer ;
// - fondus d'entrée et de sortie, volume, Snap (marqueurs sur les passages à zéro),
//   silence du début, lecture inversée, stéréo / gauche-droite / mono, inversion de phase ;
// - nom du fichier, favori, dossier ;
// - accordeur en arc de cercle (référence La = 440 Hz, réglable en glissant).
// Rien n'est jamais écrit dans le fichier du son : tout est gardé dans le kit.
class SampleEditor final : public juce::Component,
                           private juce::ChangeListener
{
public:
    SampleEditor (KitModel&, SequencerEngine&, AppState&, int track);
    ~SampleEditor() override;

    std::function<void()> onClose;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void sync();
    const dko::Track* track() const;
    void editTrack (std::function<void (dko::Track::Edit&, dko::Track&)>, bool quiet);
    float snapped (float fraction) const;
    void analysePitch();
    void tuneToNearest();

    juce::Rectangle<int> card() const;
    juce::Rectangle<float> waveArea() const;
    juce::Rectangle<float> overviewArea() const;
    juce::Rectangle<float> tunerArea() const;
    juce::Rectangle<float> referenceBox() const;
    float xOf (float fraction) const;           // fraction du son → x dans la forme d'onde
    float fractionAt (float x) const;

    enum class Marker { none, start, end, loopStart, loopEnd, overview, reference };
    Marker markerAt (juce::Point<float>) const;

    KitModel& kit;
    SequencerEngine& engine;
    AppState& state;
    int index;

    widgets::IconButton heartButton { 10 }, folderButton { 1 }, closeButton { 22 };
    juce::TextButton stereoButtons[3], invertButton { juce::String::fromUTF8 ("Ø") }, reverseButton { juce::String::fromUTF8 ("À l'envers") };
    juce::TextButton oneShotButton { "Une fois" }, loopButton { "Boucle" }, snapButton { "Snap" };
    juce::TextButton silenceButton { juce::String::fromUTF8 ("Supprimer le silence du début") }, playButton { juce::String::fromUTF8 ("Écouter") };
    juce::Slider fadeIn, fadeOut, volume;
    juce::Slider transpose, detune;                 // accordeur : demi-tons + centièmes
    juce::TextButton tuneButton { "Accorder sur la note" };
    juce::Slider envAmount, envAttack, envDecay, envSustain, envRelease;   // enveloppe de hauteur
    std::unique_ptr<juce::Component> envCurve;      // courbe de l'enveloppe, poignées à la souris
    juce::Rectangle<int> envArea;
    bool syncing = false;

    double viewStart = 0.0, viewEnd = 1.0;      // partie visible (zoom)
    Marker dragging = Marker::none, hover = Marker::none;
    double dragViewStart = 0.0;
    float dragReference = 440.0f;

    std::shared_ptr<const SampleData> analysed;
    float analysedStart = -1.0f;
    double pitchHz = 0.0;
    bool held = false;                          // « Écouter » tenu (boucle jouée tant qu'on appuie)

    // Résumé de la forme d'onde (min/max par paquet) pour l'affichage rapide des longs sons.
    static constexpr int bucket = 256;
    std::vector<float> peaks;
    std::shared_ptr<const SampleData> peaksOf;
    void drawWave (juce::Graphics&, juce::Rectangle<float>, double from, double to, juce::Colour) const;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SampleEditor)
};
