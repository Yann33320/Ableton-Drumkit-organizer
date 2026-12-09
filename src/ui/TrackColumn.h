#pragma once

#include "Widgets.h"
#include "Layout.h"
#include "../AppState.h"
#include "../KitModel.h"

// Colonne fixe des pistes, la même sur la Carte et le Séquenceur : pastille aux initiales,
// nom, son, M (muet) et S (solo). Clic : choisir (clic sur la pastille : écouter).
// Double-clic : renommer. Clic droit : menu. Glisser : réordonner. Molette : faire défiler.
// À droite, une bande : sur la Carte, une flèche par piste (met le son choisi sur la piste) ;
// sur le Séquenceur, une poignée par piste (glisser la piste vers Ableton en clip MIDI).
// En bas : la mini-carte du kit (un point par piste, à sa place dans le nuage).
class TrackColumn final : public juce::Component,
                          public juce::SettableTooltipClient,
                          private juce::ChangeListener,
                          private juce::Timer
{
public:
    TrackColumn (KitModel&, SequencerEngine&, AppState&);
    ~TrackColumn() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    enum class Mode { map, sequencer };
    void setMode (Mode);

    // Carte : couleur du son choisi (transparent = aucun son choisi, pas de flèches).
    void setArrowColour (juce::Colour);
    std::function<void (int track)> onAssign;
    std::function<void (int track)> onLayer;          // Maj + flèche : empiler le son choisi (3.3.1)
    std::function<void (int track)> onLayers;         // clic droit sur la pastille : fenêtre « Sons empilés »

    // Échange à chaud : bouton à deux flèches sur chaque piste. Allumé, chaque son cliqué
    // sur la Carte remplace celui de la piste (-1 = éteint).
    void setHotSwapTrack (int);
    int getHotSwapTrack() const               { return hotSwapTrack; }
    std::function<void (int track)> onHotSwap;
    std::function<void (int track, bool wholeKit)> onMutate;   // bouton « Muter » (brin d'ADN) et menu
    std::function<void (int track)> onTrackSettings;  // « Réglages de la piste… » (menu)     // la piste (ou -1) vient d'être choisie

    // Défilement partagé avec le Séquenceur (les lignes restent alignées).
    int getScroll() const                     { return scroll; }
    void setScroll (int);
    void scrollToTrack (int);
    std::function<void()> onScrolled;

    void addTrack();
    void showTrackMenu (int track);
    void startRename (int track);

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;

    juce::Rectangle<int> listArea() const;
    juce::Rectangle<int> rowBounds (int track) const;          // dans la colonne (sans la bande)
    juce::Rectangle<int> addButtonBounds() const;
    int trackAt (juce::Point<int>) const;
    juce::Rectangle<int> muteBounds (int track) const;
    juce::Rectangle<int> soloBounds (int track) const;
    juce::Rectangle<int> swapBounds (int track) const;
    juce::Rectangle<int> mutateBounds (int track) const;
    juce::Rectangle<int> padBounds (int track) const;
    juce::Rectangle<int> stripBounds (int track) const;
    int maxScroll() const;
    void dragMidi (int track);
    void paintMiniMap (juce::Graphics&, juce::Rectangle<int>);

    KitModel& kit;
    SequencerEngine& engine;
    AppState& state;
    Mode mode = Mode::map;
    juce::Colour arrowColour { juce::Colours::transparentBlack };

    int scroll = 0;
    int hotSwapTrack = -1;
    int hoverTrack = -1, hoverStrip = -1;
    bool hoverAdd = false, hoverSwap = false, hoverMutate = false;

    int downTrack = -1, dropIndex = -1;
    bool reordering = false, downOnStrip = false, midiDragged = false;

    std::unique_ptr<juce::TextEditor> renameEditor;
    int renaming = -1;

    // Mini-carte : position de chaque son dans le dernier calcul de la carte.
    std::shared_ptr<const MapData> mapSeen;
    std::map<juce::String, int> soundIndex;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackColumn)
};
