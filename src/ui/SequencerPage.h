#pragma once

#include "Widgets.h"
#include "Layout.h"
#include "TrackColumn.h"

class PluginProcessor;

// Écran Séquenceur (façon XO, avec nos corrections) : patterns A, B, C… sans limite, ordre de
// lecture libre, longueur et mesure ; une ligne par piste, alignée sur la colonne des pistes,
// avec tous les réglages (son, niveau, pan, enveloppe, hauteur, tonalité, filtre, vélocité,
// lecture inversée et groupe de coupure, envois FX 1 et 2, groove, décalage) et les cases.
// En bas : l'accentuation dessinée à la main, et les effets FX 1 / FX 2.
class SequencerPage final : public juce::Component,
                            private juce::ChangeListener,
                            private juce::Timer
{
public:
    SequencerPage (PluginProcessor&, TrackColumn&);
    ~SequencerPage() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    void syncScroll();                     // la colonne des pistes a défilé
    void importGroove (int track);         // choisir un .agr ; l'appliquer à la piste (si track >= 0)
    void showGroovePool (juce::Component& anchor);   // fenêtre des grooves utilisés dans le kit

    std::function<void (int)> onEditSound; // clic sur la forme d'onde d'une piste
    void selectPattern (int);              // clic sur un pattern : il est affiché et joué seul
    void playChainFrom (int chainIndex);   // clic dans l'ordre de lecture : tout l'ordre, depuis ce pattern

    // Carte : la ligne complète d'une piste, affichée en bas de la Carte (même mise en page).
    void showDockRow (juce::Component& host, int track, juce::Rectangle<int> bounds);
    void hideDockRow();
    int getDockTrack() const;
    void closePluginWindows();

    // Positions des colonnes de réglages, partagées par l'en-tête et chaque ligne.
    struct Columns
    {
        juce::Range<int> sound, level, pan, env, pitch, tone, filter, vel, play, sends, acc, grid, groove, nudge;
    };
    Columns columns() const;
    int stepsPerPage() const;              // cases visibles d'un coup (16 si la place manque)
    int firstVisibleStep() const           { return page * stepsPerPage(); }

    class Row;
    class PatternBar;
    class AccentEditor;
    class EffectSlot;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void rebuildRows();
    void layoutRows();
    void updateLengthBoxes();

    PluginProcessor& processor;
    KitModel& kit;
    SequencerEngine& engine;
    TrackColumn& column;

    std::unique_ptr<PatternBar> patternBar;
    juce::Component rowsArea;
    juce::OwnedArray<Row> rows;
    std::unique_ptr<Row> dockRow;
    std::unique_ptr<AccentEditor> accent;
    juce::OwnedArray<EffectSlot> effects;

    juce::ComboBox lengthBox, signatureBox;
    juce::TextButton groovesButton { "Grooves" };
    juce::TextButton tripletButton { "Ternaire" };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::OwnedArray<juce::TextButton> pageButtons;
    int page = 0;

    juce::Rectangle<int> header, labels, bottom, fxArea;
    int playingStep = -1, playingChain = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SequencerPage)
};
