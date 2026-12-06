#pragma once

#include "Theme.h"
#include "../AppState.h"

// Forme d'onde façon oscilloscope : ligne lime avec halo, remplissage miroir discret,
// grille fine, balayage de gauche à droite au chargement, tête de lecture avec traînée
// lumineuse, et zones qui diffèrent du son de référence qui pulsent brièvement.
// Ne se redessine en continu que pendant une animation.
class WaveformView final : public juce::Component, private juce::Timer
{
public:
    WaveformView();

    // start et span (secondes) : la portion du son affichée ; toutes les ondes d'un groupe
    // reçoivent le même span pour être sur la même échelle de temps.
    void setClip (std::shared_ptr<const AudioClip>, double start, double span);
    void setReference (std::shared_ptr<const AudioClip>, double referenceStart);
    void setPlayback (PreviewPlayer*, int playerId);
    void playbackChanged()                          { startTimerHz (60); }   // à appeler après play()/stop()
    void setHighlighted (bool);
    void setReduceAnimations (bool);

    std::function<void (double secondsInClip)> onClick;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override   { repaint(); }
    void mouseExit (const juce::MouseEvent&) override    { repaint(); }

private:
    void timerCallback() override;
    void rebuild();
    void startAnimation();
    double xToSeconds (float x) const;
    float secondsToX (double s) const;

    std::shared_ptr<const AudioClip> clip, reference;
    double start = 0.0, span = 1.0, referenceStart = 0.0;
    PreviewPlayer* player = nullptr;
    int playerId = -1;
    bool highlighted = false, reduceAnimations = false;

    std::vector<float> lo, hi;                 // enveloppe par colonne de pixels
    std::vector<juce::Range<float>> diffZones; // en pixels
    double animationStart = 0.0;
    float sweep = 1.0f, pulse = 0.0f;
    bool wasPlaying = false;
};
