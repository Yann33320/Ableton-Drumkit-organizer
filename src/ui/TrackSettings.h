#pragma once

#include "Widgets.h"
#include "../KitModel.h"

// Fenêtre « Réglages de la piste » (clic droit sur une piste → Réglages…) : tous les réglages
// d'une piste au même endroit, en grand, avec leur valeur écrite. Chaque changement est annulable.
class TrackSettings final : public juce::Component,
                            private juce::ChangeListener
{
public:
    TrackSettings (KitModel&, int track);
    ~TrackSettings() override;

    std::function<void()> onClose;
    std::function<void (int)> onEditSound;
    std::function<void (int)> onMutate;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void sync();
    juce::Rectangle<int> card() const;

    struct Knob
    {
        const char* label;
        std::function<float (const dko::Track&)> get;
        std::function<void (dko::Track&, float)> set;
        std::function<juce::String (float)> text;
        double min, max, def;
        juce::Slider slider;
    };

    KitModel& kit;
    int index;
    bool syncing = false;
    juce::OwnedArray<Knob> knobs;
    juce::ComboBox output, note, choke, groove, circuit, voices;
    juce::TextButton reverse { juce::String::fromUTF8 ("Lecture à l'envers") }, mute { "Muet" }, solo { "Solo" };
    juce::TextButton keepLow { "Garder le grave" };
    juce::TextButton editSound { juce::String::fromUTF8 ("Édition du son…") }, mutate { juce::String::fromUTF8 ("Muter…") };
    widgets::IconButton closeButton { 22 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackSettings)
};
