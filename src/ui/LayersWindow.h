#pragma once

#include "Widgets.h"
#include "../KitModel.h"

// Fenêtre « Sons empilés » d'une piste (3.3.1) : le son principal et jusqu'à 3 couches qui
// jouent en même temps. Chaque couche a son volume, son panoramique, sa hauteur, son point de
// départ, Muet et Retirer ; « Écouter la piste » joue tout l'empilement. Ouverte par un clic droit sur la pastille de la piste ou
// par le menu de la piste. Tout est annulable (Ctrl/Cmd+Z).
class LayersWindow final : public juce::Component,
                           private juce::ChangeListener
{
public:
    LayersWindow (KitModel&, SequencerEngine&, int track);
    ~LayersWindow() override;

    std::function<void()> onClose;
    // Son choisi sur la Carte (chemin et catégorie), vide s'il n'y en a pas.
    std::function<std::pair<juce::String, int>()> getMapSound;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void sync();
    juce::Rectangle<int> card() const;
    juce::Rectangle<int> rowBounds (int layer) const;   // 0 : son principal, 1.. : couches
    void addLayer (const juce::String& path, int category);

    struct LayerRow
    {
        juce::Slider level, pan, pitch, start;
        juce::TextButton mute { "Muet" }, remove { "Retirer" };
    };

    KitModel& kit;
    SequencerEngine& engine;
    int index;
    bool syncing = false;
    juce::OwnedArray<LayerRow> rows;
    juce::TextButton addFromMap { juce::String::fromUTF8 ("+  Son choisi sur la Carte") };
    juce::TextButton addFromFile { juce::String::fromUTF8 ("+  Choisir un fichier…") };
    juce::TextButton listen { juce::String::fromUTF8 ("Écouter la piste") };
    widgets::IconButton closeButton { 22 };
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LayersWindow)
};
