#include "TrackSettings.h"

namespace
{
    constexpr int cardWidth = 760, cardHeight = 780;

    juce::String signedText (float v, int decimals, const char* unit)
    {
        return (v > 0.0f ? "+" : "") + juce::String (v, decimals) + juce::String::fromUTF8 (unit);
    }
    juce::String percent (float v)   { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; }
}

TrackSettings::TrackSettings (KitModel& k, int track) : kit (k), index (track)
{
    setWantsKeyboardFocus (true);

    const auto add = [this] (const char* label, std::function<float (const dko::Track&)> get, std::function<void (dko::Track&, float)> set,
                             std::function<juce::String (float)> text, double min, double max, double def)
    {
        auto* knob = knobs.add (new Knob { label, std::move (get), std::move (set), std::move (text), min, max, def, {} });
        auto& s = knob->slider;
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        s.setRange (min, max, 0.0);
        s.setDoubleClickReturnValue (true, def);
        s.onDragStart = [this] { kit.beginGesture(); };
        s.onValueChange = [this, knob]
        {
            if (syncing) return;
            const auto v = (float) knob->slider.getValue();
            const auto i = index;
            auto set = knob->set;
            kit.editQuiet ([i, v, set] (dko::Kit& kk) { if (juce::isPositiveAndBelow (i, (int) kk.tracks.size())) set (kk.tracks[(size_t) i], v); });
        };
        addAndMakeVisible (s);
    };

    add ("NIVEAU", [] (const dko::Track& t) { return t.level; }, [] (dko::Track& t, float v) { t.level = v; },
         [] (float v) { return juce::String (juce::Decibels::gainToDecibels (dko::Track::gainOf (v), -60.0f), 1) + " dB"; }, 0.0, 1.0, 60.0 / 66.0);
    add ("PANORAMIQUE", [] (const dko::Track& t) { return t.pan; }, [] (dko::Track& t, float v) { t.pan = v; },
         [] (float v) { return std::abs (v) < 0.01f ? juce::String ("Centre") : (v < 0.0f ? "G " : "D ") + juce::String (juce::roundToInt (std::abs (v) * 100.0f)); }, -1.0, 1.0, 0.0);
    add ("PAN ALÉATOIRE", [] (const dko::Track& t) { return t.randomPan; }, [] (dko::Track& t, float v) { t.randomPan = v; },
         [] (float v) { return v < 0.005f ? juce::String ("Aucun") : percent (v); }, 0.0, 1.0, 0.0);
    add ("HAUTEUR", [] (const dko::Track& t) { return t.pitch; }, [] (dko::Track& t, float v) { t.pitch = std::round (v * 10.0f) / 10.0f; },
         [] (float v) { return signedText (v, 1, " demi-tons"); }, -24.0, 24.0, 0.0);
    add ("DETUNE", [] (const dko::Track& t) { return t.detune; }, [] (dko::Track& t, float v) { t.detune = std::round (v); },
         [] (float v) { return signedText (std::round (v), 0, " cents"); }, -50.0, 50.0, 0.0);
    add ("ATTAQUE", [] (const dko::Track& t) { return t.attack; }, [] (dko::Track& t, float v) { t.attack = v; },
         [] (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + " ms"; }, 0.0, 1.0, 0.0);
    add ("CHUTE", [] (const dko::Track& t) { return t.decay; }, [] (dko::Track& t, float v) { t.decay = v; },
         [] (float v) { return v >= 0.999f ? juce::String::fromUTF8 ("Son entier") : percent (v); }, 0.0, 1.0, 1.0);
    add ("TONALITÉ", [] (const dko::Track& t) { return t.tone; }, [] (dko::Track& t, float v) { t.tone = v; },
         [] (float v) { return std::abs (v) < 0.01f ? juce::String ("Neutre") : (v < 0.0f ? "Sourd " : "Brillant ") + percent (std::abs (v)); }, -1.0, 1.0, 0.0);
    add ("FILTRE", [] (const dko::Track& t) { return t.filter; }, [] (dko::Track& t, float v) { t.filter = v; },
         [] (float v) { return std::abs (v) < 0.01f ? juce::String ("Aucun") : (v < 0.0f ? "Passe-bas " : "Passe-haut ") + percent (std::abs (v)); }, -1.0, 1.0, 0.0);
    add ("DRIVE", [] (const dko::Track& t) { return t.drive; }, [] (dko::Track& t, float v) { t.drive = v; },
         [] (float v) { return v < 0.005f ? juce::String ("Aucun") : percent (v); }, 0.0, 1.0, 0.0);
    add ("RÉSONANCE", [] (const dko::Track& t) { return t.resonance; }, [] (dko::Track& t, float v) { t.resonance = v; }, percent, 0.0, 1.0, 0.2);
    add ("VÉLOCITÉ", [] (const dko::Track& t) { return t.velSens; }, [] (dko::Track& t, float v) { t.velSens = v; }, percent, 0.0, 1.0, 0.5);
    add ("ENVOI FX 1", [] (const dko::Track& t) { return t.send1; }, [] (dko::Track& t, float v) { t.send1 = v; }, percent, 0.0, 1.0, 0.0);
    add ("ENVOI FX 2", [] (const dko::Track& t) { return t.send2; }, [] (dko::Track& t, float v) { t.send2 = v; }, percent, 0.0, 1.0, 0.0);
    add ("DOSAGE DU GROOVE", [] (const dko::Track& t) { return t.swing; }, [] (dko::Track& t, float v) { t.swing = v; }, percent, 0.0, 1.0, 0.0);
    add ("DÉCALAGE", [] (const dko::Track& t) { return t.nudge; }, [] (dko::Track& t, float v) { t.nudge = v; },
         [] (float v) { return signedText (v * 25.0f, 1, " ms"); }, -1.0, 1.0, 0.0);

    output.addItem ("Sortie principale", 1);
    for (int i = 1; i <= dko::Kit::numOutputs; ++i)
        output.addItem (juce::String::fromUTF8 ("Sortie séparée « Piste ") + juce::String (i) + juce::String::fromUTF8 (" »"), i + 1);
    output.onChange = [this] { if (! syncing) { const auto v = output.getSelectedId() - 1, i = index; kit.edit ([i, v] (dko::Kit& kk) { kk.tracks[(size_t) i].output = v; }); } };

    for (int n = 0; n <= 127; ++n)
        note.addItem (juce::MidiMessage::getMidiNoteName (n, true, true, 3) + "  (" + juce::String (n) + ")", n + 1);
    note.onChange = [this] { if (! syncing) { const auto v = note.getSelectedId() - 1, i = index; kit.edit ([i, v] (dko::Kit& kk) { kk.tracks[(size_t) i].note = v; }); } };

    choke.addItem ("Aucun", 1);
    for (int c = 1; c <= 4; ++c)
        choke.addItem ("Groupe " + juce::String (c), c + 1);
    choke.onChange = [this] { if (! syncing) { const auto v = choke.getSelectedId() - 1, i = index; kit.edit ([i, v] (dko::Kit& kk) { kk.tracks[(size_t) i].choke = v; }); } };

    for (int type = 0; type < dko::numFilterTypes; ++type)
        circuit.addItem (dko::filterTypeName (type), type + 1);
    circuit.onChange = [this]
    {
        if (! syncing) { const auto v = circuit.getSelectedId() - 1, i = index; kit.edit ([i, v] (dko::Kit& kk) { kk.tracks[(size_t) i].filterType = v; }); }
        circuit.setTooltip (dko::filterTypeDescription (circuit.getSelectedId() - 1));
    };

    voices.addItem (juce::String::fromUTF8 ("Mono (coup précédent en fondu)"), 1);
    for (int v : { 2, 3, 4, 6, 8 })
        voices.addItem (juce::String (v) + " voix", v);
    voices.onChange = [this] { if (! syncing) { const auto v = voices.getSelectedId(), i = index; kit.edit ([i, v] (dko::Kit& kk) { kk.tracks[(size_t) i].voices = v; }); } };

    groove.onChange = [this]
    {
        if (syncing) return;
        const auto id = groove.getSelectedId();
        const auto type = id >= 1000 ? 100 + (id - 1000) : id - 1;
        const auto i = index;
        kit.edit ([i, type] (dko::Kit& kk)
        {
            auto& t = kk.tracks[(size_t) i];
            t.groove = type;
            t.grooveName = kk.grooveNameOf (type);
        });
    };

    for (auto* c : { &output, &note, &choke, &groove, &circuit, &voices })
        addAndMakeVisible (*c);

    for (auto* b : { &reverse, &mute, &solo, &keepLow })
    {
        theme::makeChip (*b);
        addAndMakeVisible (*b);
    }
    reverse.onClick = [this] { const auto i = index; kit.edit ([i] (dko::Kit& kk) { kk.tracks[(size_t) i].reverse = ! kk.tracks[(size_t) i].reverse; }); };
    mute.onClick    = [this] { const auto i = index; kit.edit ([i] (dko::Kit& kk) { kk.tracks[(size_t) i].mute = ! kk.tracks[(size_t) i].mute; }); };
    solo.onClick    = [this] { const auto i = index; kit.edit ([i] (dko::Kit& kk) { kk.tracks[(size_t) i].solo = ! kk.tracks[(size_t) i].solo; }); };
    keepLow.setTooltip (juce::String::fromUTF8 ("Le grave et le niveau restent quand la résonance monte (passe-bas des circuits PRD et Diode surtout)"));
    keepLow.onClick = [this] { const auto i = index; kit.edit ([i] (dko::Kit& kk) { kk.tracks[(size_t) i].keepLow = ! kk.tracks[(size_t) i].keepLow; }); };

    theme::makePrimary (editSound);
    editSound.onClick = [this] { if (onEditSound) onEditSound (index); };
    addAndMakeVisible (editSound);
    theme::makeChip (mutate);
    mutate.setTooltip (juce::String::fromUTF8 ("Crée des variantes de ce son (graine et mutations)"));
    mutate.onClick = [this] { if (onMutate) onMutate (index); };
    addAndMakeVisible (mutate);

    closeButton.setTooltip (juce::String::fromUTF8 ("Fermer (Échap)"));
    closeButton.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible (closeButton);

    kit.addChangeListener (this);
    sync();
}

TrackSettings::~TrackSettings()
{
    kit.removeChangeListener (this);
}

void TrackSettings::changeListenerCallback (juce::ChangeBroadcaster*)
{
    if (! juce::isPositiveAndBelow (index, (int) kit.get().tracks.size()))
    {
        if (onClose) onClose();
        return;
    }
    sync();
}

void TrackSettings::sync()
{
    const auto& k = kit.get();
    if (! juce::isPositiveAndBelow (index, (int) k.tracks.size()))
        return;
    const auto& t = k.tracks[(size_t) index];
    const juce::ScopedValueSetter<bool> svs (syncing, true);

    for (auto* knob : knobs)
        if (! knob->slider.isMouseButtonDown())
            knob->slider.setValue (knob->get (t), juce::dontSendNotification);

    output.setSelectedId (t.output + 1, juce::dontSendNotification);
    note.setSelectedId (t.note + 1, juce::dontSendNotification);
    choke.setSelectedId (t.choke + 1, juce::dontSendNotification);
    circuit.setSelectedId (t.filterType + 1, juce::dontSendNotification);
    circuit.setTooltip (dko::filterTypeDescription (t.filterType));
    voices.setSelectedId (juce::jlimit (1, 8, t.voices) == 5 || t.voices == 7 ? t.voices - 1 : juce::jlimit (1, 8, t.voices), juce::dontSendNotification);
    keepLow.setToggleState (t.keepLow, juce::dontSendNotification);

    groove.clear (juce::dontSendNotification);
    for (int g = 0; g < dko::Kit::numBuiltInGrooves; ++g)
        groove.addItem (dko::Kit::builtInGrooveName (g), g + 1);
    for (int g = 0; g < (int) k.grooves.size(); ++g)
        groove.addItem (k.grooves[(size_t) g].name, 1000 + g);
    groove.setSelectedId (t.groove >= 100 ? 1000 + (t.groove - 100) : t.groove + 1, juce::dontSendNotification);

    reverse.setToggleState (t.reverse, juce::dontSendNotification);
    mute.setToggleState (t.mute, juce::dontSendNotification);
    solo.setToggleState (t.solo, juce::dontSendNotification);
    editSound.setEnabled (t.sample.isNotEmpty());
    mutate.setEnabled (t.sample.isNotEmpty());
    repaint();
}

juce::Rectangle<int> TrackSettings::card() const
{
    return getLocalBounds().withSizeKeepingCentre (juce::jmin (cardWidth, getWidth() - 40), juce::jmin (cardHeight, getHeight() - 40));
}

void TrackSettings::resized()
{
    const auto c = card();
    closeButton.setBounds (c.getRight() - 32 - 40, c.getY() + 24, 40, 40);

    // Deux colonnes de glissières : libellé au-dessus, valeur à droite.
    auto body = c.reduced (32, 0).withTrimmedTop (96).withTrimmedBottom (226);
    const auto colWidth = (body.getWidth() - 40) / 2;
    const auto perCol = (knobs.size() + 1) / 2;
    const auto rowH = body.getHeight() / perCol;
    for (int i = 0; i < knobs.size(); ++i)
    {
        const auto col = i / perCol, row = i % perCol;
        knobs[i]->slider.setBounds (body.getX() + col * (colWidth + 40), body.getY() + row * rowH + 18, colWidth, 22);
    }

    auto bottom = c.reduced (32, 0).withTop (c.getBottom() - 216).withHeight (60);
    const auto w = (bottom.getWidth() - 3 * 12) / 4;
    for (auto* box : { &output, &note, &choke, &groove })
    {
        box->setBounds (bottom.removeFromLeft (w).withTrimmedTop (22).withHeight (32));
        bottom.removeFromLeft (12);
    }
    auto second = c.reduced (32, 0).withTop (c.getBottom() - 146).withHeight (60);
    for (auto* box : { &circuit, &voices })
    {
        box->setBounds (second.removeFromLeft (w).withTrimmedTop (22).withHeight (32));
        second.removeFromLeft (12);
    }
    keepLow.setBounds (second.removeFromLeft (w).withTrimmedTop (22).withHeight (32));

    auto last = c.reduced (32, 0).withTop (c.getBottom() - 70).withHeight (40);
    editSound.setBounds (last.removeFromRight (180));
    last.removeFromRight (8);
    mutate.setBounds (last.removeFromRight (100));
    reverse.setBounds (last.removeFromLeft (170));
    last.removeFromLeft (8);
    mute.setBounds (last.removeFromLeft (70));
    last.removeFromLeft (8);
    solo.setBounds (last.removeFromLeft (70));
}

void TrackSettings::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.6f));
    const auto c = card().toFloat();
    g.setColour (theme::background);
    g.fillRoundedRectangle (c, theme::mediaRadius);
    g.setColour (theme::text.withAlpha (0.1f));
    g.drawRoundedRectangle (c.reduced (0.5f), theme::mediaRadius, 1.0f);

    const auto& k = kit.get();
    if (! juce::isPositiveAndBelow (index, (int) k.tracks.size()))
        return;
    const auto& t = k.tracks[(size_t) index];

    auto head = juce::Rectangle<float> (c.getX() + 32.0f, c.getY() + 24.0f, c.getWidth() - 140.0f, 44.0f);
    g.setFont (theme::label());
    g.setColour (theme::accent);
    g.drawText (juce::String::fromUTF8 ("RÉGLAGES DE LA PISTE"), head.removeFromTop (16.0f), juce::Justification::centredLeft);
    g.setFont (theme::title (22.0f));
    g.setColour (theme::text);
    g.drawText (t.name + (t.sample.isEmpty() ? juce::String() : juce::String::fromUTF8 ("  ·  ") + widgets::sampleName (t.sample)),
                head, juce::Justification::centredLeft, true);

    for (auto* knob : knobs)
    {
        auto r = knob->slider.getBounds().toFloat().translated (0.0f, -18.0f).withHeight (16.0f);
        g.setFont (theme::label());
        g.setColour (theme::textDim);
        g.drawText (juce::String::fromUTF8 (knob->label), r, juce::Justification::centredLeft);
        g.setFont (theme::mono (11.5f));
        g.setColour (theme::text);
        g.drawText (knob->text ((float) knob->slider.getValue()), r, juce::Justification::centredRight);
    }

    const char* boxLabels[] = { "SORTIE VERS ABLETON", "NOTE MIDI", "GROUPE DE COUPURE", "GROOVE", "CIRCUIT DU FILTRE", "VOIX" };
    int i = 0;
    for (auto* box : { &output, &note, &choke, &groove, &circuit, &voices })
    {
        g.setFont (theme::label());
        g.setColour (theme::textDim);
        g.drawText (juce::String::fromUTF8 (boxLabels[i++]), box->getBounds().translated (0, -20).withHeight (16), juce::Justification::centredLeft);
    }
}

void TrackSettings::mouseDown (const juce::MouseEvent& e)
{
    if (! card().contains (e.getPosition()) && onClose)
        onClose();
}

bool TrackSettings::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        if (onClose) onClose();
        return true;
    }
    return false;
}
