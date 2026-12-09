#include "SequencerPage.h"
#include "../PluginProcessor.h"

using namespace layout;

namespace
{
    constexpr int headerHeight = 56;
    constexpr int bottomHeight = 166;
    constexpr int minStepWidth = 18;

    juce::Colour trackColour (const dko::Track& t)   { return theme::categoryColour (t.category); }

    int stepsPerBeat (const dko::Kit& k)
    {
        if (juce::isPositiveAndBelow (k.editPattern, (int) k.patterns.size()) && k.patterns[(size_t) k.editPattern].triplet)
            return 3;                                     // 3.3.1 : grille ternaire, 3 cases par temps
        return k.beatUnit == 8 ? 2 : 4;
    }

    // Bouton rond du séquenceur, sans zone de texte, valeur affichée en info-bulle.
    void setupKnob (juce::Slider& s, double min, double max, double def, bool bipolar, const juce::String& tip)
    {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s.setRange (min, max, 0.0);
        s.setDoubleClickReturnValue (true, def);
        s.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
        s.setMouseDragSensitivity (160);
        s.setScrollWheelEnabled (false);
        s.setPopupDisplayEnabled (true, true, nullptr, 1200);
        s.setTooltip (tip);
        if (bipolar)
            widgets::setBipolar (s);
    }

    void setupMini (juce::Slider& s, double min, double max, double def, bool bipolar, const juce::String& tip)
    {
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s.setRange (min, max, 0.0);
        s.setDoubleClickReturnValue (true, def);
        s.setScrollWheelEnabled (false);
        s.setPopupDisplayEnabled (true, true, nullptr, 1200);
        s.setTooltip (tip);
        if (bipolar)
            widgets::setBipolar (s);
    }
}

//==============================================================================
// Une ligne : réglages de la piste + cases.
class SequencerPage::Row final : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    Row (SequencerPage& o, int index) : owner (o), track (index)
    {
        const auto knob = [this] (juce::Slider& s, double min, double max, double def, bool bip, const char* tip, std::function<void (dko::Track&, float)> set)
        {
            setupKnob (s, min, max, def, bip, juce::String::fromUTF8 (tip));
            connect (s, std::move (set));
        };
        const auto mini = [this] (juce::Slider& s, double min, double max, double def, bool bip, const char* tip, std::function<void (dko::Track&, float)> set)
        {
            setupMini (s, min, max, def, bip, juce::String::fromUTF8 (tip));
            connect (s, std::move (set));
        };

        knob (level, 0.0, 1.0, 60.0 / 66.0, false, "Niveau", [] (dko::Track& t, float v) { t.level = v; });
        knob (pan, -1.0, 1.0, 0.0, true, "Panoramique (gauche ← milieu → droite)", [] (dko::Track& t, float v) { t.pan = v; });
        knob (pitch, -24.0, 24.0, 0.0, true, "Hauteur, en demi-tons", [] (dko::Track& t, float v) { t.pitch = v; });
        knob (tone, -1.0, 1.0, 0.0, true, "Tonalité (sourd ← milieu → brillant)", [] (dko::Track& t, float v) { t.tone = v; });
        knob (vel, 0.0, 1.0, 0.5, false, "Sensibilité à la vélocité", [] (dko::Track& t, float v) { t.velSens = v; });
        knob (nudge, -1.0, 1.0, 0.0, true, "Décalage (en avance ← milieu → en retard, 25 ms max)", [] (dko::Track& t, float v) { t.nudge = v; });
        mini (filter, -1.0, 1.0, 0.0, true, "Filtre (passe-bas ← milieu → passe-haut)", [] (dko::Track& t, float v) { t.filter = v; });
        mini (send1, 0.0, 1.0, 0.0, false, "Envoi vers FX 1", [] (dko::Track& t, float v) { t.send1 = v; });
        mini (send2, 0.0, 1.0, 0.0, false, "Envoi vers FX 2", [] (dko::Track& t, float v) { t.send2 = v; });
        mini (swing, 0.0, 1.0, 0.0, false, "Groove : dosage du type choisi au-dessus", [] (dko::Track& t, float v) { t.swing = v; });

        pitch.setRange (-24.0, 24.0, 1.0);
        pitch.textFromValueFunction = [] (double v) { return (v > 0 ? "+" : "") + juce::String ((int) v) + " st"; };
        level.textFromValueFunction = [] (double v) { const auto g = dko::Track::gainOf ((float) v); return g <= 0.0f ? juce::String ("-inf dB") : juce::String (juce::Decibels::gainToDecibels (g), 1) + " dB"; };
        pan.textFromValueFunction = [] (double v) { return std::abs (v) < 0.01 ? juce::String ("C") : (v < 0 ? "L" : "R") + juce::String (juce::roundToInt (std::abs (v) * 100.0)); };
        nudge.textFromValueFunction = [] (double v) { return juce::String (v * 25.0, 1) + " ms"; };
        swing.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + " %"; };

        for (auto* c : std::initializer_list<juce::Component*> { &level, &pan, &pitch, &tone, &vel, &nudge, &filter, &send1, &send2, &swing })
            addAndMakeVisible (c);
    }

    void connect (juce::Slider& s, std::function<void (dko::Track&, float)> set)
    {
        s.onDragStart = [this] { gesture = true; owner.kit.beginGesture(); };
        s.onDragEnd = [this] { gesture = false; };
        s.onValueChange = [this, &s, set]
        {
            if (syncing)
                return;
            const auto i = track;
            const auto v = (float) s.getValue();
            auto f = [i, v, set] (dko::Kit& k) { if (juce::isPositiveAndBelow (i, (int) k.tracks.size())) set (k.tracks[(size_t) i], v); };
            if (gesture) owner.kit.editQuiet (f);
            else         owner.kit.edit (f);   // double-clic (retour à la valeur de départ)
        };
    }

    void sync()
    {
        const auto& k = owner.kit.get();
        if (! juce::isPositiveAndBelow (track, (int) k.tracks.size()))
            return;
        const auto& t = k.tracks[(size_t) track];
        const auto c = trackColour (t);
        syncing = true;
        const std::pair<juce::Slider*, float> values[] = {
            { &level, t.level }, { &pan, t.pan }, { &pitch, t.pitch }, { &tone, t.tone }, { &vel, t.velSens },
            { &nudge, t.nudge }, { &filter, t.filter }, { &send1, t.send1 }, { &send2, t.send2 }, { &swing, t.swing } };
        for (auto& [s, v] : values)
        {
            if (! s->isMouseButtonDown())
                s->setValue (v, juce::dontSendNotification);
            widgets::setColour (*s, c);
        }
        syncing = false;
        repaint();
    }

    void resized() override
    {
        const auto cols = owner.columns();
        const auto cy = getHeight() / 2;
        const auto knobAt = [&] (juce::Slider& s, juce::Range<int> r) { s.setBounds (r.getStart(), cy - 17, r.getLength(), 34); };
        knobAt (level, cols.level);
        knobAt (pan, cols.pan);
        knobAt (pitch, cols.pitch);
        knobAt (tone, cols.tone);
        knobAt (vel, cols.vel);
        knobAt (nudge, cols.nudge);
        filter.setBounds (cols.filter.getStart(), cy - 14, cols.filter.getLength(), 20);
        send1.setBounds (cols.sends.getStart() + 12, cy - 17, cols.sends.getLength() - 12, 16);
        send2.setBounds (cols.sends.getStart() + 12, cy + 1, cols.sends.getLength() - 12, 16);
        swing.setBounds (cols.groove.getStart(), cy + 2, cols.groove.getLength(), 16);
    }

    // Zones dessinées à la main (son, enveloppe, lecture, cases).
    juce::Rectangle<int> soundBox() const   { const auto c = owner.columns().sound; return { c.getStart(), getHeight() / 2 - 15, c.getLength(), 30 }; }
    juce::Rectangle<int> envBox() const     { const auto c = owner.columns().env;   return { c.getStart(), getHeight() / 2 - 15, c.getLength(), 30 }; }
    juce::Rectangle<int> reverseBox() const { const auto c = owner.columns().play;  return { c.getStart() + 2, getHeight() / 2 - 17, c.getLength() - 4, 15 }; }
    juce::Rectangle<int> voicesBox() const  { const auto c = owner.columns().play;  return { c.getStart() + 2, getHeight() / 2 + 2, c.getLength() - 4, 15 }; }
    juce::Rectangle<int> accentBox() const  { const auto c = owner.columns().acc;   return { c.getStart() + 1, getHeight() / 2 - 9, 18, 18 }; }
    juce::Rectangle<int> circuitBox() const { const auto c = owner.columns().filter; return { c.getStart(), getHeight() / 2 + 9, c.getLength(), 13 }; }

    juce::Rectangle<float> stepBox (int visibleIndex, int perPage, int perBeat) const
    {
        const auto c = owner.columns().grid;
        const auto groups = (perPage + perBeat - 1) / perBeat;
        const auto groupGap = 6.0f;
        const auto w = ((float) c.getLength() - groupGap * (float) (groups - 1)) / (float) perPage;
        const auto x = (float) c.getStart() + (float) visibleIndex * w + (float) (visibleIndex / perBeat) * groupGap;
        return juce::Rectangle<float> (x, (float) getHeight() / 2.0f - 24.0f, w, 22.0f).reduced (2.0f, 0.0f);
    }

    // Sous chaque case : une ligne de points pour le roulement, une pour la hauteur du pas.
    juce::Rectangle<float> rollBox (int visibleIndex, int perPage, int perBeat) const
    {
        const auto b = stepBox (visibleIndex, perPage, perBeat);
        return { b.getX(), b.getBottom() + 1.0f, b.getWidth(), 12.0f };   // 3.3.1 : points plus gros
    }

    juce::Rectangle<float> tuneBox (int visibleIndex, int perPage, int perBeat) const
    {
        const auto b = stepBox (visibleIndex, perPage, perBeat);
        return { b.getX(), b.getBottom() + 13.0f, b.getWidth(), 13.0f };
    }

    // 0 : case, 1 : point de roulement, 2 : point de hauteur.
    std::pair<int, int> hitStep (juce::Point<int> p) const
    {
        const auto& k = owner.kit.get();
        const auto perPage = owner.stepsPerPage();
        const auto perBeat = stepsPerBeat (k);
        for (int i = 0; i < perPage; ++i)
        {
            const auto step = owner.firstVisibleStep() + i;
            if (stepBox (i, perPage, perBeat).expanded (2.0f, 1.0f).contains (p.toFloat()))  return { step, 0 };
            if (rollBox (i, perPage, perBeat).expanded (2.0f, 0.0f).contains (p.toFloat()))  return { step, 1 };
            if (tuneBox (i, perPage, perBeat).expanded (2.0f, 3.0f).contains (p.toFloat()))  return { step, 2 };
        }
        return { -1, 0 };
    }

    juce::Rectangle<int> grooveNameBox() const
    {
        const auto gr = owner.columns().groove;
        return { gr.getStart(), getHeight() / 2 - 18, gr.getLength(), 18 };
    }

    int stepAt (juce::Point<int> p) const
    {
        const auto& k = owner.kit.get();
        const auto perPage = owner.stepsPerPage();
        const auto perBeat = stepsPerBeat (k);
        for (int i = 0; i < perPage; ++i)
            if (stepBox (i, perPage, perBeat).expanded (2.0f, 6.0f).contains (p.toFloat()))
                return owner.firstVisibleStep() + i;
        return -1;
    }

    void paint (juce::Graphics& g) override
    {
        const auto& k = owner.kit.get();
        if (! juce::isPositiveAndBelow (track, (int) k.tracks.size()))
            return;

        const auto& t = k.tracks[(size_t) track];
        const auto c = trackColour (t);

        if (track == owner.kit.getSelectedTrack())
        {
            g.setColour (theme::raised.withAlpha (0.55f));
            g.fillRect (getLocalBounds());
        }

        // Son : forme d'onde miniature (inversée si la lecture l'est). Clic : écouter.
        {
            auto box = soundBox().toFloat();
            const auto data = owner.kit.sampleOf (t.sample);
            if (data == nullptr || data->forward.getNumSamples() == 0)
            {
                g.setColour (theme::text.withAlpha (0.12f));
                g.drawLine (box.getX(), box.getCentreY(), box.getRight(), box.getCentreY(), 1.0f);
            }
            else
            {
                const auto& buf = t.reverse ? data->reversed : data->forward;
                const auto n = buf.getNumSamples();
                const auto bars = (int) box.getWidth() / 2;
                g.setColour (c);
                for (int b = 0; b < bars; ++b)
                {
                    const auto from = (int) ((juce::int64) n * b / bars), to = juce::jmax (from + 1, (int) ((juce::int64) n * (b + 1) / bars));
                    const auto peak = buf.getMagnitude (0, from, juce::jmin (to, n) - from);
                    const auto h = juce::jlimit (1.0f, box.getHeight(), peak * box.getHeight());
                    g.fillRect (box.getX() + (float) b * 2.0f, box.getCentreY() - h * 0.5f, 1.2f, h);
                }
            }
        }

        // Enveloppe : montée (attaque), puis chute jusqu'à la longueur choisie ; trois poignées
        // comme dans Ableton (sommet = attaque, fin = chute, point du milieu = forme de la chute).
        {
            const auto box = envBox().toFloat();
            const auto hnd = envHandles (t);
            const auto ax = hnd.attack.x, dx = hnd.decay.x;
            const auto exponent = 0.5f + t.curve * 3.5f;
            juce::Path p;
            p.startNewSubPath (box.getX(), box.getBottom());
            p.lineTo (ax, box.getY());
            for (int i = 1; i <= 20; ++i)
            {
                const auto u = (float) i / 20.0f;
                const auto level = t.decay >= 0.999f ? 1.0f - 0.25f * u : std::pow (1.0f - u, exponent);
                p.lineTo (ax + (dx - ax) * u, box.getBottom() - level * box.getHeight());
            }
            p.lineTo (dx, box.getBottom());
            auto fill = p;
            fill.closeSubPath();
            g.setColour (c.withAlpha (0.16f));
            g.fillPath (fill);
            g.setColour (c);
            g.strokePath (p, juce::PathStrokeType (1.5f));
            const auto dot = [&] (juce::Point<float> at, Mode m, float size)
            {
                const auto hot = mode == m || hoverHandle == m;
                g.setColour (hot ? c.brighter (0.4f) : theme::text);
                g.fillEllipse (juce::Rectangle<float> (hot ? size + 2.0f : size, hot ? size + 2.0f : size).withCentre (at));
            };
            dot (hnd.attack, Mode::attack, 6.0f);
            dot (hnd.decay, Mode::decay, 6.0f);
            g.setColour (theme::text.withAlpha (0.6f));
            dot (hnd.curve, Mode::curve, 4.5f);
        }

        // Lecture : inversée (⇆) et nombre de voix (M = Mono, 2..8).
        {
            const auto rev = reverseBox().toFloat(), vb = voicesBox().toFloat();
            g.setColour (t.reverse ? c : theme::raised.brighter (0.06f));
            g.fillRoundedRectangle (rev, 4.0f);
            g.setColour (t.reverse ? theme::background : theme::textDim);
            g.setFont (theme::bold (10.5f));
            g.drawText (juce::String::fromUTF8 ("⇆"), rev, juce::Justification::centred);
            g.setColour (t.voices > 1 ? c.withAlpha (0.25f) : theme::raised.brighter (0.06f));
            g.fillRoundedRectangle (vb, 4.0f);
            g.setColour (t.voices > 1 ? c.brighter (0.3f) : theme::textDim);
            g.setFont (theme::bold (9.5f));
            g.drawText (t.voices <= 1 ? juce::String ("M") : juce::String (t.voices) + "v", vb, juce::Justification::centred);
        }

        // Filtre : circuit choisi, écrit sous la glissière (clic : changer).
        {
            const auto cb = circuitBox().toFloat();
            g.setFont (theme::mono (8.5f));
            g.setColour (std::abs (t.filter) > 0.02f || t.drive > 0.001f ? c.brighter (0.2f) : theme::textDim);
            g.drawText (dko::filterTypeName (t.filterType) + (t.drive > 0.001f ? " D" + juce::String (juce::roundToInt (t.drive * 100.0f)) : juce::String())
                            + juce::String::fromUTF8 (" ▾"), cb, juce::Justification::centred, false);
        }

        // Accentuation : case « appliquée à cette piste ».
        {
            const auto ab = accentBox().toFloat();
            const auto on = t.accentOn;
            g.setColour (on ? c.withAlpha (0.9f) : theme::raised.brighter (0.06f));
            g.fillRoundedRectangle (ab, 4.0f);
            g.setColour (on ? theme::background : theme::textDim);
            g.setFont (theme::bold (10.0f));
            g.drawText ("A", ab, juce::Justification::centred);
            if (on && (t.accentAmount <= 0.0f || ! owner.kit.get().accentOn))
            {
                g.setColour (theme::background.withAlpha (0.45f));
                g.fillRoundedRectangle (ab, 4.0f);   // appliquée, mais sans effet pour l'instant
            }
        }

        // Envois : petits « 1 » et « 2 » devant les glissières.
        {
            const auto s = owner.columns().sends;
            g.setFont (theme::mono (10.0f));
            g.setColour (theme::textDim);
            g.drawText ("1", s.getStart(), getHeight() / 2 - 17, 10, 16, juce::Justification::centredLeft);
            g.drawText ("2", s.getStart(), getHeight() / 2 + 1, 10, 16, juce::Justification::centredLeft);
        }

        // Groove : type choisi (menu au clic) au-dessus de la glissière de dosage.
        {
            const auto box = grooveNameBox().toFloat();
            g.setColour (theme::raised.withAlpha (0.6f));
            g.fillRoundedRectangle (box.reduced (0.0f, 1.0f), 4.0f);
            g.setFont (theme::body (10.5f));
            g.setColour (t.swing > 0.0f ? theme::text : theme::textDim);
            g.drawFittedText (k.grooveNameOf (t.groove) + juce::String::fromUTF8 (" ▾"), box.toNearestInt().reduced (3, 0), juce::Justification::centred, 1, 1.0f);
        }

        // Cases du pattern affiché.
        const auto perPage = owner.stepsPerPage();
        const auto perBeat = stepsPerBeat (k);
        const auto length = k.patterns[(size_t) k.editPattern].length;
        for (int i = 0; i < perPage; ++i)
        {
            const auto step = owner.firstVisibleStep() + i;
            auto box = stepBox (i, perPage, perBeat);
            if (step >= length)
            {
                g.setColour (theme::text.withAlpha (0.02f));
                g.fillRoundedRectangle (box, 5.0f);
                continue;
            }

            const auto v = t.stepAt (k.editPattern, step);

            // Roulement : 1 à 4 petits points ; hauteur : un point qui monte ou descend.
            {
                const auto roll = t.rollAt (k.editPattern, step);
                const auto rb = rollBox (i, perPage, perBeat);
                const auto dot = 4.6f, gap = 2.0f;
                const auto total = (float) roll * dot + (float) (roll - 1) * gap;
                for (int r = 0; r < roll; ++r)
                {
                    g.setColour (roll > 1 ? c.withAlpha (v > 0.0f ? 1.0f : 0.5f) : theme::text.withAlpha (0.18f));
                    g.fillEllipse (rb.getCentreX() - total * 0.5f + (float) r * (dot + gap), rb.getCentreY() - dot * 0.5f, dot, dot);
                }

                const auto tune = t.tuneAt (k.editPattern, step);
                const auto tb = tuneBox (i, perPage, perBeat);
                if (tune == 0)
                {
                    g.setColour (theme::text.withAlpha (0.18f));
                    g.fillEllipse (juce::Rectangle<float> (4.6f, 4.6f).withCentre (tb.getCentre()));
                }
                else
                {
                    g.setColour (c.withAlpha (v > 0.0f ? 1.0f : 0.5f));
                    g.setFont (theme::mono (10.0f));
                    g.drawText ((tune > 0 ? "+" : "") + juce::String (tune), tb, juce::Justification::centred);
                }

                // Survol d'un point : petits chevrons ‹ › qui viennent l'encadrer (on voit lequel on va régler).
                if (step == hoverStep && hoverPart != 0)
                {
                    const auto box = hoverPart == 1 ? rb : tb;
                    const auto k01 = (float) juce::jlimit (0.0, 1.0, (juce::Time::getMillisecondCounterHiRes() - hoverAt) / 140.0);
                    const auto ease = 1.0f - (1.0f - k01) * (1.0f - k01);
                    const auto spread = juce::jmin (box.getWidth() * 0.5f - 1.0f, 9.0f + 4.0f * (1.0f - ease));
                    g.setColour (theme::text.withAlpha (0.25f * ease));
                    g.fillRoundedRectangle (box.withSizeKeepingCentre (juce::jmin (box.getWidth(), spread * 2.0f + 4.0f), box.getHeight()), 4.0f);
                    g.setColour (theme::text.withAlpha (0.9f * ease));
                    g.setFont (theme::bold (11.0f));
                    g.drawText (juce::String::fromUTF8 ("‹"), juce::Rectangle<float> (box.getCentreX() - spread - 4.0f, box.getY(), 8.0f, box.getHeight()), juce::Justification::centred);
                    g.drawText (juce::String::fromUTF8 ("›"), juce::Rectangle<float> (box.getCentreX() + spread - 4.0f, box.getY(), 8.0f, box.getHeight()), juce::Justification::centred);
                }
            }

            if (v > 0.0f)
            {
                g.setColour (c.withAlpha (0.35f + 0.65f * v));
                g.fillRoundedRectangle (box, 5.0f);
                // Vélocité : petite barre claire en bas de la case.
                g.setColour (theme::text.withAlpha (0.55f));
                g.fillRoundedRectangle (box.removeFromBottom (3.0f).reduced (3.0f, 0.0f).withWidth ((box.getWidth() - 6.0f) * v), 1.0f);
            }
            else
            {
                g.setColour ((step / perBeat) % 2 == 0 ? theme::raised.withAlpha (0.75f) : theme::raised.withAlpha (0.5f));
                g.fillRoundedRectangle (box, 5.0f);
            }

            if (step == owner.playingStep)
            {
                g.setColour (theme::text.withAlpha (0.9f));
                g.drawRoundedRectangle (stepBox (i, perPage, perBeat).expanded (1.0f), 6.0f, 1.6f);
            }
        }

        theme::drawLine (g, getLocalBounds().toFloat().removeFromBottom (1.0f));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto p = e.getPosition();
        owner.kit.selectTrack (track);
        const auto& k = owner.kit.get();
        if (! juce::isPositiveAndBelow (track, (int) k.tracks.size()))
            return;

        mode = Mode::none;

        if (soundBox().contains (p))
        {
            // Clic sur la forme d'onde : fenêtre « Édition du son » (et on l'entend).
            owner.engine.trigger (track, 1.0f);
            if (owner.onEditSound)
                owner.onEditSound (track);
            return;
        }

        if (grooveNameBox().contains (p))
        {
            showGrooveMenu();
            return;
        }

        if (reverseBox().contains (p))
        {
            owner.kit.edit ([i = track] (dko::Kit& kk) { kk.tracks[(size_t) i].reverse = ! kk.tracks[(size_t) i].reverse; });
            return;
        }

        if (voicesBox().contains (p))
        {
            showVoicesMenu();
            return;
        }

        if (accentBox().expanded (2).contains (p))
        {
            owner.kit.edit ([i = track] (dko::Kit& kk) { kk.tracks[(size_t) i].accentOn = ! kk.tracks[(size_t) i].accentOn; });
            return;
        }

        if (circuitBox().contains (p))
        {
            showCircuitMenu();
            return;
        }

        if (envBox().expanded (6, 8).contains (p))
        {
            // Comme dans Ableton : on attrape la poignée la plus proche, qui suit ensuite la souris.
            const auto& t = k.tracks[(size_t) track];
            const auto h = envHandles (t);
            const auto pf = p.toFloat();
            const auto da = pf.getDistanceFrom (h.attack), dd = pf.getDistanceFrom (h.decay), dc = pf.getDistanceFrom (h.curve);
            mode = da <= dd && da <= dc ? Mode::attack : (dc < dd ? Mode::curve : Mode::decay);
            startCurve = t.curve;
            owner.kit.beginGesture();
            return;
        }

        const auto [step, part] = hitStep (p);
        if (step < 0 || step >= k.patterns[(size_t) k.editPattern].length)
            return;

        if (part != 0)
        {
            // Points sous la case : glisser vers le haut / le bas.
            owner.kit.beginGesture();
            downStep = step;
            mode = part == 1 ? Mode::roll : Mode::tune;
            startInt = part == 1 ? k.tracks[(size_t) track].rollAt (k.editPattern, step)
                                 : k.tracks[(size_t) track].tuneAt (k.editPattern, step);
            return;
        }

        const auto v = k.tracks[(size_t) track].stepAt (k.editPattern, step);

        if (e.mods.isPopupMenu())
        {
            showStepMenu (step, v);
            return;
        }

        owner.kit.beginGesture();
        downStep = lastStep = step;
        downValue = v;
        mode = v > 0.0f ? Mode::stepOn : Mode::paintOn;
        if (v <= 0.0f)
            setStep (step, 1.0f);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        const auto& k = owner.kit.get();
        if (! juce::isPositiveAndBelow (track, (int) k.tracks.size()))
            return;

        if (mode == Mode::attack || mode == Mode::decay || mode == Mode::curve)
        {
            // La poignée reste sous la souris : attaque = sommet, chute = fin de la courbe,
            // courbe = point au milieu de la chute (vers le haut : plus douce, vers le bas : plus sèche).
            const auto box = envBox().toFloat();
            const auto& t = k.tracks[(size_t) track];
            const auto x = (float) e.x;
            const auto ax = box.getX() + box.getWidth() * 0.25f * t.attack;
            const auto m = mode;
            const auto value = m == Mode::attack ? juce::jlimit (0.0f, 1.0f, (x - box.getX()) / (box.getWidth() * 0.25f))
                             : m == Mode::decay  ? juce::jlimit (0.02f, 1.0f, (x - ax) / juce::jmax (1.0f, box.getRight() - ax))
                                                 : juce::jlimit (0.0f, 1.0f, startCurve + (float) e.getDistanceFromDragStartY() / 40.0f);
            owner.kit.editQuiet ([i = track, value, m] (dko::Kit& kk)
            {
                auto& tr = kk.tracks[(size_t) i];
                if (m == Mode::attack)     tr.attack = value;
                else if (m == Mode::decay) tr.decay = value >= 0.985f ? 1.0f : value;
                else                       tr.curve = value;
            });
            return;
        }

        if (mode == Mode::roll || mode == Mode::tune)
        {
            const auto dy = -e.getDistanceFromDragStartY();
            const auto isRoll = mode == Mode::roll;
            const auto value = isRoll ? juce::jlimit (1, 4, startInt + dy / 12) : juce::jlimit (-24, 24, startInt + dy / 6);
            owner.kit.editQuiet ([i = track, step = downStep, value, isRoll] (dko::Kit& kk)
            {
                auto& t = kk.tracks[(size_t) i];
                if (isRoll) t.setRoll (kk.editPattern, step, value);
                else        t.setTune (kk.editPattern, step, value);
            });
            return;
        }

        if (mode == Mode::stepOn)
        {
            // Glisser vers le haut / le bas sur une case allumée : vélocité.
            if (std::abs (e.getDistanceFromDragStartY()) > 3 && std::abs (e.getDistanceFromDragStartX()) < 8)
            {
                mode = Mode::velocity;
            }
            else if (std::abs (e.getDistanceFromDragStartX()) > 6)
            {
                mode = Mode::paintOff;
                setStep (downStep, 0.0f);
            }
        }

        if (mode == Mode::velocity)
        {
            const auto v = juce::jlimit (0.05f, 1.0f, downValue - (float) e.getDistanceFromDragStartY() / 60.0f);
            setStep (downStep, v);
            return;
        }

        if (mode == Mode::paintOn || mode == Mode::paintOff)
        {
            const auto step = stepAt ({ e.getPosition().x, getHeight() / 2 });
            if (step >= 0 && step != lastStep && step < k.patterns[(size_t) k.editPattern].length)
            {
                lastStep = step;
                setStep (step, mode == Mode::paintOn ? 1.0f : 0.0f);
            }
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        // Simple clic sur une case allumée : elle s'éteint.
        if (mode == Mode::stepOn && e.getDistanceFromDragStart() < 4)
            setStep (downStep, 0.0f);
        mode = Mode::none;
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (envBox().expanded (6, 8).contains (e.getPosition()))
            owner.kit.edit ([i = track] (dko::Kit& k) { auto& t = k.tracks[(size_t) i]; t.attack = 0.0f; t.decay = 1.0f; t.curve = 0.5f; });

        // Double-clic sur un point : retour à 1 roulement / hauteur 0.
        const auto [step, part] = hitStep (e.getPosition());
        if (step >= 0 && part != 0)
            owner.kit.edit ([i = track, step = step, part = part] (dko::Kit& k)
            {
                auto& t = k.tracks[(size_t) i];
                if (part == 1) t.setRoll (k.editPattern, step, 1);
                else           t.setTune (k.editPattern, step, 0);
            });
    }

    struct EnvHandles { juce::Point<float> attack, decay, curve; };

    EnvHandles envHandles (const dko::Track& t) const
    {
        const auto box = envBox().toFloat();
        const auto ax = box.getX() + box.getWidth() * 0.25f * t.attack;
        const auto dx = ax + (box.getRight() - ax) * t.decay;
        const auto exponent = 0.5f + t.curve * 3.5f;
        const auto levelAt = [&] (float u) { return t.decay >= 0.999f ? 1.0f - 0.25f * u : std::pow (1.0f - u, exponent); };
        return { { ax, box.getY() },
                 { dx, box.getBottom() - levelAt (1.0f) * box.getHeight() },
                 { ax + (dx - ax) * 0.5f, box.getBottom() - levelAt (0.5f) * box.getHeight() } };
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        // Texte du panneau d'aide (survol) selon la zone.
        const auto p = e.getPosition();
        const auto tip = soundBox().contains (p)   ? "Son de la piste : clic pour l'écouter et ouvrir « Édition du son »."
                       : envBox().expanded (6, 8).contains (p) ? "Enveloppe, comme dans Ableton : le sommet règle l'attaque, le point de fin la chute, le point du milieu la forme de la chute. Double-clic : retour au départ."
                       : reverseBox().contains (p) ? "Lecture à l'envers."
                       : voicesBox().contains (p)  ? "Voix : Mono = le coup précédent s'éteint en douceur (conseillé pour les 808) ; 2 à 8 voix = les coups se superposent."
                       : circuitBox().contains (p) ? "Circuit du filtre (SVF, MS2, DFM, PRD, Diode), Drive et résonance : clic pour choisir."
                       : accentBox().expanded (2).contains (p) ? "A : l'accentuation s'applique à cette piste. Sa courbe se dessine en bas quand la piste est choisie."
                       : grooveNameBox().contains (p) ? "Type de groove : clic pour le choisir, la glissière dessous règle son dosage."
                       : hitStep (p).first >= 0 ? "Cases : clic pour allumer ou éteindre, glisser pour peindre, haut / bas pour la vélocité. Points dessous : roulement et hauteur du pas."
                       : "";
        setTooltip (juce::String::fromUTF8 (tip));

        {
            const auto [hs, hp] = hitStep (p);
            if (hs != hoverStep || hp != hoverPart)
            {
                hoverStep = hs;
                hoverPart = hs >= 0 ? hp : 0;
                hoverAt = juce::Time::getMillisecondCounterHiRes();
                if (hoverPart != 0) startTimerHz (60); else stopTimer();
                repaint();
            }
        }

        auto h = Mode::none;
        const auto& k = owner.kit.get();
        if (envBox().expanded (6, 8).contains (e.getPosition()) && juce::isPositiveAndBelow (track, (int) k.tracks.size()))
        {
            const auto hnd = envHandles (k.tracks[(size_t) track]);
            const auto p = e.position;
            const auto da = p.getDistanceFrom (hnd.attack), dd = p.getDistanceFrom (hnd.decay), dc = p.getDistanceFrom (hnd.curve);
            h = da <= dd && da <= dc ? Mode::attack : (dc < dd ? Mode::curve : Mode::decay);
        }
        setMouseCursor (h == Mode::none ? juce::MouseCursor::NormalCursor
                        : h == Mode::curve ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::LeftRightResizeCursor);
        if (h != hoverHandle)
        {
            hoverHandle = h;
            repaint (envBox().expanded (8));
        }
    }

    void mouseExit (const juce::MouseEvent&) override
    {
        if (hoverHandle != Mode::none) { hoverHandle = Mode::none; repaint(); }
        if (hoverStep >= 0) { hoverStep = -1; hoverPart = 0; stopTimer(); repaint(); }
    }

    void showVoicesMenu()
    {
        const auto& t = owner.kit.get().tracks[(size_t) track];
        juce::PopupMenu m;
        m.addSectionHeader ("Voix de la piste");
        m.addItem (1, juce::String::fromUTF8 ("Mono : le coup précédent s'éteint en douceur (conseillé pour les 808)"), true, t.voices <= 1);
        for (int v : { 2, 3, 4, 6, 8 })
            m.addItem (v, juce::String (v) + juce::String::fromUTF8 (" voix : les coups se superposent"), true, t.voices == v);
        juce::Component::SafePointer<Row> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe] (int id)
        {
            if (safe != nullptr && id > 0)
                safe->owner.kit.edit ([i = safe->track, id] (dko::Kit& kk) { kk.tracks[(size_t) i].voices = id; });
        });
    }

    void showCircuitMenu()
    {
        const auto& t = owner.kit.get().tracks[(size_t) track];
        juce::PopupMenu m;
        m.addSectionHeader ("Circuit du filtre");
        for (int type = 0; type < dko::numFilterTypes; ++type)
            m.addItem (1 + type, dko::filterTypeName (type) + "  -  " + dko::filterTypeDescription (type), true, t.filterType == type);
        m.addSeparator();
        juce::PopupMenu drive;
        for (int d : { 0, 20, 40, 60, 80, 100 })
            drive.addItem (100 + d, d == 0 ? juce::String ("Aucun") : juce::String (d) + " %", true, juce::roundToInt (t.drive * 100.0f) == d);
        m.addSubMenu ("Drive", drive);
        juce::PopupMenu res;
        for (int r : { 0, 20, 40, 60, 80, 100 })
            res.addItem (300 + r, juce::String (r) + " %", true, juce::roundToInt (t.resonance * 100.0f) == r);
        m.addSubMenu (juce::String::fromUTF8 ("Résonance"), res);
        m.addItem (500, "Garder le grave", true, t.keepLow);
        m.addSeparator();
        m.addItem (600, juce::String::fromUTF8 ("Réglages fins de la piste…"));
        juce::Component::SafePointer<Row> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe] (int id)
        {
            if (safe == nullptr || id == 0)
                return;
            if (id == 600)
            {
                if (safe->owner.column.onTrackSettings)
                    safe->owner.column.onTrackSettings (safe->track);
                return;
            }
            safe->owner.kit.edit ([i = safe->track, id] (dko::Kit& kk)
            {
                auto& tr = kk.tracks[(size_t) i];
                if (id >= 1 && id <= dko::numFilterTypes) tr.filterType = id - 1;
                else if (id >= 100 && id < 300)           tr.drive = (float) (id - 100) / 100.0f;
                else if (id >= 300 && id < 500)           tr.resonance = (float) (id - 300) / 100.0f;
                else if (id == 500)                       tr.keepLow = ! tr.keepLow;
            });
        });
    }

    void showGrooveMenu()
    {
        const auto& k = owner.kit.get();
        const auto& t = k.tracks[(size_t) track];
        juce::PopupMenu m;
        m.addSectionHeader ("Type de groove");
        for (int g = 0; g < dko::Kit::numBuiltInGrooves; ++g)
            m.addItem (1 + g, dko::Kit::builtInGrooveName (g), true, t.groove == g);
        if (! k.grooves.empty())
        {
            m.addSectionHeader (juce::String::fromUTF8 ("Grooves importés"));
            for (int g = 0; g < (int) k.grooves.size(); ++g)
                m.addItem (1 + 100 + g, k.grooves[(size_t) g].name, true, t.groove == 100 + g);
        }
        m.addSeparator();
        m.addItem (999, juce::String::fromUTF8 ("Importer un groove Ableton (.agr)…"));
        juce::Component::SafePointer<Row> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe] (int id)
        {
            if (safe == nullptr || id == 0)
                return;
            if (id == 999)
            {
                safe->owner.importGroove (safe->track);
                return;
            }
            const auto type = id - 1;
            safe->owner.kit.edit ([i = safe->track, type] (dko::Kit& kk)
            {
                auto& tr = kk.tracks[(size_t) i];
                tr.groove = type;
                tr.grooveName = type >= 100 ? kk.grooves[(size_t) (type - 100)].name : juce::String();
                if (tr.swing <= 0.0f)
                    tr.swing = 0.5f;      // pour l'entendre tout de suite
            });
        });
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        owner.mouseWheelMove (e.getEventRelativeTo (&owner), w);
    }

    void setStep (int step, float v)
    {
        owner.kit.editQuiet ([i = track, step, v] (dko::Kit& k)
        {
            auto& t = k.tracks[(size_t) i];
            auto& steps = t.steps;
            if (juce::isPositiveAndBelow (k.editPattern, (int) steps.size()) && juce::isPositiveAndBelow (step, dko::Kit::maxSteps))
            {
                steps[(size_t) k.editPattern][(size_t) step] = v;
                if (v <= 0.0f)
                    t.setTune (k.editPattern, step, 0);   // 3.3.1 : une note supprimée remet sa hauteur à zéro
            }
        });
    }

    void showStepMenu (int step, float current)
    {
        juce::PopupMenu m;
        m.addSectionHeader (juce::String::fromUTF8 ("Vélocité de la case ") + juce::String (step + 1));
        for (int pct : { 100, 75, 50, 25 })
            m.addItem (pct, juce::String (pct) + " %", true, current > 0.0f && juce::roundToInt (current * 100.0f) == pct);
        m.addItem (1, "Vider la case", current > 0.0f);
        juce::Component::SafePointer<Row> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe, step] (int id)
        {
            if (safe == nullptr || id == 0)
                return;
            safe->owner.kit.beginGesture();
            safe->setStep (step, id == 1 ? 0.0f : (float) id / 100.0f);
        });
    }

    SequencerPage& owner;
    int track;
    bool syncing = false, gesture = false;

    juce::Slider level, pan, pitch, tone, vel, nudge, filter, send1, send2, swing;

    enum class Mode { none, stepOn, paintOn, paintOff, velocity, attack, decay, curve, roll, tune };
    Mode mode = Mode::none, hoverHandle = Mode::none;
    int hoverStep = -1, hoverPart = 0;           // point survolé (1 : roulement, 2 : hauteur)
    double hoverAt = 0.0;
    void timerCallback() override
    {
        repaint();
        if (juce::Time::getMillisecondCounterHiRes() - hoverAt > 200.0)
            stopTimer();
    }
    int downStep = -1, lastStep = -1, startInt = 0;
    float downValue = 0.0f, startValue = 0.0f, startCurve = 0.0f;
};

//==============================================================================
// Patterns (A, B, C… et « + ») et ordre de lecture (lettres posées dans l'ordre voulu).
class SequencerPage::PatternBar final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit PatternBar (SequencerPage& o) : owner (o) {}

    static constexpr int chip = 30;

    juce::Rectangle<int> patternChip (int i) const   { return { 108 + i * (chip + 6), getHeight() / 2 - chip / 2, chip, chip }; }
    int chainStart() const
    {
        const auto n = (int) owner.kit.get().patterns.size();
        return patternChip (n).getRight() + 22 + 150;
    }
    juce::Rectangle<int> chainChip (int i) const     { return { chainStart() + i * (chip + 4), getHeight() / 2 - chip / 2, chip, chip }; }

    void paint (juce::Graphics& g) override
    {
        const auto& k = owner.kit.get();
        const auto n = (int) k.patterns.size();

        g.setFont (theme::label());
        g.setColour (theme::textFaint);
        g.drawText ("PATTERNS", 16, 0, 90, getHeight(), juce::Justification::centredLeft);

        const auto playingPattern = owner.playingChain >= 0 && k.playsChain() && owner.playingChain < (int) k.chain.size() ? k.chain[(size_t) owner.playingChain] : -1;
        for (int i = 0; i <= n; ++i)
        {
            const auto r = patternChip (i).toFloat();
            if (i == n)
            {
                g.setColour (hover == i ? theme::raised.brighter (0.1f) : theme::raised);
                g.fillEllipse (r);
                theme::drawIcon (g, 14, r.withSizeKeepingCentre (13.0f, 13.0f), theme::textDim, 1.7f);
                continue;
            }
            const auto selected = i == k.editPattern;
            g.setColour (selected ? theme::text : (hover == i ? theme::raised.brighter (0.1f) : theme::raised));
            g.fillEllipse (r);
            if (i == playingPattern && ! selected)
            {
                g.setColour (theme::accent);
                g.drawEllipse (r.reduced (0.5f), 1.5f);
            }
            g.setColour (selected ? theme::background : theme::text);
            g.setFont (theme::bold (12.5f));
            g.drawText (dko::Kit::patternName (i), r, juce::Justification::centred);
        }

        const auto sepX = (float) patternChip (n).getRight() + 11.0f;
        theme::drawLine (g, { sepX, 14.0f, 1.0f, (float) getHeight() - 28.0f }, true);

        g.setFont (theme::label());
        g.setColour (theme::textFaint);
        g.drawText ("ORDRE DE LECTURE", (int) sepX + 12, 0, 140, getHeight(), juce::Justification::centredLeft);

        const auto& chain = k.chain;
        for (int i = 0; i <= (int) chain.size(); ++i)
        {
            auto r = chainChip (i).toFloat();
            if (dragFrom >= 0 && i == dragFrom)
                continue;
            if (i == (int) chain.size())
            {
                juce::Path outline;
                outline.addRoundedRectangle (r.reduced (0.5f), 7.0f);
                const float dashes[] = { 3.0f, 3.0f };
                juce::Path dashed;
                juce::PathStrokeType (1.0f).createDashedStroke (dashed, outline, dashes, 2);
                g.setColour (theme::text.withAlpha (hover == 1000 + i ? 0.35f : 0.18f));
                g.fillPath (dashed);
                theme::drawIcon (g, 14, r.withSizeKeepingCentre (12.0f, 12.0f), theme::textDim, 1.6f);
                continue;
            }
            const auto playing = i == owner.playingChain && ! k.soloPattern;
            g.setColour (playing ? theme::accent : (hover == 1000 + i ? theme::raised.brighter (0.1f) : theme::raised));
            g.fillRoundedRectangle (r, 7.0f);
            if (i == k.chainStart && ! k.soloPattern && chain.size() > 1)
            {
                g.setColour (theme::accent);
                g.fillRoundedRectangle (r.withHeight (3.0f).translated (0.0f, r.getHeight() + 2.0f).reduced (6.0f, 0.0f), 1.5f);   // départ
            }
            g.setColour (k.soloPattern ? theme::textDim : theme::text);
            g.setFont (theme::bold (12.5f));
            g.drawText (dko::Kit::patternName (chain[(size_t) i]), r, juce::Justification::centred);
        }

        if (dragFrom >= 0 && juce::isPositiveAndBelow (dragFrom, (int) chain.size()))
        {
            const auto r = juce::Rectangle<float> ((float) dragX - chip * 0.5f, (float) getHeight() / 2.0f - chip * 0.5f, (float) chip, (float) chip);
            g.setColour (theme::accent.withAlpha (0.85f));
            g.fillRoundedRectangle (r, 7.0f);
            g.setColour (theme::text);
            g.drawText (dko::Kit::patternName (chain[(size_t) dragFrom]), r, juce::Justification::centred);
        }

        auto hintX = chainChip ((int) chain.size()).getRight() + 14;
        g.setFont (theme::body (11.5f));
        g.setColour (theme::textFaint);
        g.drawText (chain.empty() ? juce::String::fromUTF8 ("vide : le pattern affiché tourne en boucle")
                  : k.soloPattern ? juce::String::fromUTF8 ("lecture : pattern ") + dko::Kit::patternName (k.editPattern) + juce::String::fromUTF8 (" seul · cliquer l'ordre pour tout rejouer")
                                  : juce::String::fromUTF8 ("lecture : tout l'ordre · cliquer un pattern pour le jouer seul"),
                    hintX, 0, juce::jmax (0, rightLimit - hintX), getHeight(), juce::Justification::centredLeft, true);
    }

    int hitPattern (juce::Point<int> p) const
    {
        for (int i = 0; i <= (int) owner.kit.get().patterns.size(); ++i)
            if (patternChip (i).contains (p))
                return i;
        return -1;
    }

    int hitChain (juce::Point<int> p) const
    {
        for (int i = 0; i <= (int) owner.kit.get().chain.size(); ++i)
            if (chainChip (i).contains (p))
                return i;
        return -1;
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto p = hitPattern (e.getPosition()), c = hitChain (e.getPosition());
        const auto h = p >= 0 ? p : (c >= 0 ? 1000 + c : -1);
        if (h != hover)
        {
            hover = h;
            const auto n = (int) owner.kit.get().patterns.size();
            setTooltip (p == n ? juce::String::fromUTF8 ("Nouveau pattern (copie du pattern A) · clic droit : copie du pattern affiché")
                      : p >= 0 ? juce::String::fromUTF8 ("Clic : afficher et jouer ce pattern seul · clic droit : dupliquer, effacer, supprimer…")
                      : c == (int) owner.kit.get().chain.size() ? juce::String::fromUTF8 ("Ajouter un pattern à l'ordre de lecture")
                      : c >= 0 ? juce::String::fromUTF8 ("Clic : jouer l'ordre de lecture depuis ici · glisser : réordonner · clic droit : retirer") : juce::String());
            repaint();
        }
    }

    void mouseExit (const juce::MouseEvent&) override   { hover = -1; repaint(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        auto& kit = owner.kit;
        const auto n = (int) kit.get().patterns.size();
        const auto p = hitPattern (e.getPosition());
        dragFrom = -1;

        if (p == n)
        {
            // Nouveau pattern = copie exacte du pattern A (clic droit : copie du pattern affiché).
            const auto copy = e.mods.isPopupMenu() ? kit.get().editPattern : 0;
            kit.edit ([copy] (dko::Kit& k) { k.editPattern = k.addPattern (copy); });
            owner.selectPattern (kit.get().editPattern);
            return;
        }

        if (p >= 0)
        {
            if (e.mods.isPopupMenu())
                showPatternMenu (p);
            else
                owner.selectPattern (p);
            return;
        }

        const auto c = hitChain (e.getPosition());
        const auto chainSize = (int) kit.get().chain.size();
        if (c == chainSize)
        {
            showAddToChainMenu();
            return;
        }

        if (c >= 0)
        {
            if (e.mods.isPopupMenu())
            {
                kit.edit ([c] (dko::Kit& k)
                {
                    k.chain.erase (k.chain.begin() + c);
                    k.chainStart = juce::jlimit (0, juce::jmax (0, (int) k.chain.size() - 1), k.chainStart > c ? k.chainStart - 1 : k.chainStart);
                });
                return;
            }
            dragFrom = c;
            dragX = e.x;
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragFrom >= 0 && e.getDistanceFromDragStart() > 3)
        {
            dragX = e.x;
            dragging = true;
            repaint();
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        auto& kit = owner.kit;
        if (dragFrom >= 0)
        {
            const auto from = dragFrom;
            if (dragging)
            {
                const auto size = (int) kit.get().chain.size();
                const auto to = juce::jlimit (0, size - 1, (e.x - chainStart() + (chip + 4) / 2) / (chip + 4) - (e.x > chainChip (from).getCentreX() ? 1 : 0));
                if (to != from)
                    kit.edit ([from, to] (dko::Kit& k)
                    {
                        const auto v = k.chain[(size_t) from];
                        k.chain.erase (k.chain.begin() + from);
                        k.chain.insert (k.chain.begin() + juce::jlimit (0, (int) k.chain.size(), to), v);
                    });
            }
            else
            {
                owner.playChainFrom (from);   // clic : tout l'ordre de lecture, depuis ce pattern
            }
        }
        dragFrom = -1;
        dragging = false;
        repaint();
    }

    void showPatternMenu (int p)
    {
        juce::PopupMenu m;
        m.addSectionHeader ("Pattern " + dko::Kit::patternName (p));
        m.addItem (1, "Dupliquer");
        m.addItem (2, juce::String::fromUTF8 ("Ajouter à l'ordre de lecture"));
        m.addItem (3, "Effacer toutes les cases");
        m.addSeparator();
        m.addItem (4, "Supprimer", owner.kit.get().patterns.size() > 1);
        juce::Component::SafePointer<PatternBar> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe, p] (int id)
        {
            if (safe == nullptr || id == 0)
                return;
            auto& kit = safe->owner.kit;
            if (id == 1)      { kit.edit ([p] (dko::Kit& k) { k.editPattern = k.addPattern (p); }); safe->owner.selectPattern (kit.get().editPattern); }
            else if (id == 2) kit.edit ([p] (dko::Kit& k) { k.chain.push_back (p); k.soloPattern = false; });
            else if (id == 3) kit.edit ([p] (dko::Kit& k) { for (auto& t : k.tracks) if (juce::isPositiveAndBelow (p, (int) t.steps.size())) std::fill (t.steps[(size_t) p].begin(), t.steps[(size_t) p].end(), 0.0f); });
            else if (id == 4) { kit.edit ([p] (dko::Kit& k) { k.removePattern (p); }); safe->owner.selectPattern (kit.get().editPattern); }
        });
    }

    void showAddToChainMenu()
    {
        juce::PopupMenu m;
        const auto n = (int) owner.kit.get().patterns.size();
        for (int i = 0; i < n; ++i)
            m.addItem (i + 1, "Ajouter " + dko::Kit::patternName (i));
        m.addSeparator();
        m.addItem (1000, juce::String::fromUTF8 ("Vider l'ordre de lecture"), ! owner.kit.get().chain.empty());
        juce::Component::SafePointer<PatternBar> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe] (int id)
        {
            if (safe == nullptr || id == 0)
                return;
            if (id == 1000) safe->owner.kit.edit ([] (dko::Kit& k) { k.chain.clear(); k.chainStart = 0; k.soloPattern = false; });
            else            safe->owner.kit.edit ([id] (dko::Kit& k) { k.chain.push_back (id - 1); k.soloPattern = false; });
        });
    }

    SequencerPage& owner;
    int hover = -1, dragFrom = -1, dragX = 0;
    bool dragging = false;
    int rightLimit = 0;
};

//==============================================================================
// Accentuation de la piste choisie : une valeur par case, dessinée à la souris. Chaque piste a
// sa propre courbe ; les formes et leur période (1/8, 1/4, 1/2) servent de point de départ.
class SequencerPage::AccentEditor final : public juce::Component
{
public:
    explicit AccentEditor (SequencerPage& o) : owner (o)
    {
        const char* shapes[] = { "Plat", "Sinus", "Triangle", "Rampe ↗", "Rampe ↘" };
        for (int i = 0; i < 5; ++i)
        {
            auto* b = shapeButtons.add (new juce::TextButton (juce::String::fromUTF8 (shapes[i])));
            theme::makeChip (*b);
            b->setClickingTogglesState (false);
            b->onClick = [this, i] { applyShape (i, -1); };
            addAndMakeVisible (b);
        }

        // Période des formes en valeurs de note : croche, noire, blanche. Un clic redessine
        // la forme choisie (Sinus si la courbe a été dessinée à la main) à cette période.
        const char* periods[] = { "1/8", "1/4", "1/2" };
        for (int i = 0; i < 3; ++i)
        {
            auto* b = periodButtons.add (new juce::TextButton (periods[i]));
            theme::makeChip (*b);
            b->setClickingTogglesState (false);
            b->setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < 2 ? juce::Button::ConnectedOnRight : 0));
            b->setTooltip (juce::String::fromUTF8 (i == 0 ? "Une forme par croche" : i == 1 ? "Une forme par noire (un temps)" : "Une forme par blanche (deux temps)"));
            b->onClick = [this, i] { applyShape (-1, i == 0 ? 2 : i == 1 ? 4 : 8); };
            addAndMakeVisible (b);
        }

        // Bouton à gauche de la grille : accentuation appliquée ou non (toutes les pistes).
        theme::makeChip (onButton);
        onButton.setTooltip (juce::String::fromUTF8 ("Appliquer l'accentuation (ou la couper partout sans perdre les courbes)"));
        onButton.onClick = [this] { owner.kit.edit ([] (dko::Kit& k) { k.accentOn = ! k.accentOn; }); };
        addAndMakeVisible (onButton);

        setupMini (amount, 0.0, 1.0, 0.0, false, juce::String::fromUTF8 ("Intensité de l'accentuation de la piste (0 : sans effet)"));
        amount.onDragStart = [this] { owner.kit.beginGesture(); };
        amount.onValueChange = [this]
        {
            if (! syncing)
                editTrack ([v = (float) amount.getValue()] (dko::Track& t) { t.accentAmount = v; }, true);
        };
        addAndMakeVisible (amount);
    }

    int trackIndex() const
    {
        const auto i = owner.kit.getSelectedTrack();
        return juce::isPositiveAndBelow (i, (int) owner.kit.get().tracks.size()) ? i : -1;
    }

    void editTrack (std::function<void (dko::Track&)> f, bool quiet = false)
    {
        const auto i = trackIndex();
        if (i < 0)
            return;
        auto g = [i, f] (dko::Kit& k) { f (k.tracks[(size_t) i]); };
        if (quiet) owner.kit.editQuiet (g);
        else       owner.kit.edit (g);
    }

    void applyShape (int shape, int period)
    {
        const auto i = trackIndex();
        if (i < 0)
            return;
        const auto& t = owner.kit.get().tracks[(size_t) i];
        const auto useShape = shape >= 0 ? shape : (t.accentShape >= 0 ? t.accentShape : 1);
        const auto usePeriod = period > 0 ? period : t.accentPeriod;
        editTrack ([useShape, usePeriod] (dko::Track& tr)
        {
            dko::Kit::applyAccentShape (tr, useShape, usePeriod);
            if (tr.accentAmount <= 0.0f)
                tr.accentAmount = 0.6f;
        });
    }

    void sync()
    {
        syncing = true;
        const auto i = trackIndex();
        const auto& k = owner.kit.get();
        const auto* t = i >= 0 ? &k.tracks[(size_t) i] : nullptr;
        if (t != nullptr && ! amount.isMouseButtonDown())
            amount.setValue (t->accentAmount, juce::dontSendNotification);
        widgets::setColour (amount, t != nullptr ? trackColour (*t) : theme::accent);
        for (int s = 0; s < shapeButtons.size(); ++s)
            shapeButtons[s]->setToggleState (t != nullptr && t->accentShape == s, juce::dontSendNotification);
        for (int p = 0; p < periodButtons.size(); ++p)
            periodButtons[p]->setToggleState (t != nullptr && t->accentPeriod == (p == 0 ? 2 : p == 1 ? 4 : 8), juce::dontSendNotification);
        for (auto* b : shapeButtons) b->setEnabled (t != nullptr);
        for (auto* b : periodButtons) b->setEnabled (t != nullptr);
        amount.setEnabled (t != nullptr);
        const auto on = k.accentOn;
        onButton.setButtonText (on ? "ON" : "OFF");
        onButton.setToggleState (on, juce::dontSendNotification);
        syncing = false;
        repaint();
    }

    juce::Rectangle<float> curveArea() const   { return getLocalBounds().toFloat().withTrimmedTop (46.0f).withTrimmedBottom (14.0f).withTrimmedLeft (66.0f).withTrimmedRight (16.0f); }

    void resized() override
    {
        // Une seule rangée, de gauche à droite, sans jamais se chevaucher : titre, formes,
        // période (bloc de trois boutons collés), puis l'intensité qui prend la place restante.
        auto top = getLocalBounds().withHeight (46).reduced (16, 10);
        top.removeFromLeft (150);
        for (auto* b : shapeButtons)
        {
            const auto w = juce::jmax (48, b->getBestWidthForHeight (26) + 8);
            b->setBounds (top.removeFromLeft (w).withSizeKeepingCentre (w, 26));
            top.removeFromLeft (4);
        }
        top.removeFromLeft (12);
        for (auto* b : periodButtons)
            b->setBounds (top.removeFromLeft (44).withSizeKeepingCentre (44, 26));
        top.removeFromLeft (16 + 62);   // place du mot « Intensité »
        const auto w = juce::jlimit (60, 160, top.getWidth());
        amount.setBounds (top.removeFromLeft (w).withSizeKeepingCentre (w, 20));

        const auto area = curveArea();
        onButton.setBounds (16, (int) area.getCentreY() - 13, 42, 26);
    }

    void paint (juce::Graphics& g) override
    {
        const auto& k = owner.kit.get();
        const auto i = trackIndex();
        const auto* t = i >= 0 ? &k.tracks[(size_t) i] : nullptr;
        const auto colour = t != nullptr ? trackColour (*t) : theme::accent;

        g.setFont (theme::label());
        g.setColour (theme::textFaint);
        g.drawText ("ACCENTUATION", 16, 6, 140, 18, juce::Justification::centredLeft);
        g.setFont (theme::body (11.0f));
        g.setColour (t != nullptr ? colour : theme::textDim);
        g.drawText (t != nullptr ? t->name : juce::String::fromUTF8 ("aucune piste"), 16, 22, 130, 18, juce::Justification::centredLeft, true);
        g.setColour (theme::textDim);
        g.drawText (juce::String::fromUTF8 ("Intensité"), amount.getX() - 62, amount.getY(), 58, amount.getHeight(), juce::Justification::centredRight);

        const auto area = curveArea();
        const auto length = k.patterns[(size_t) k.editPattern].length;
        const auto w = area.getWidth() / (float) length;
        const auto dim = t == nullptr || t->accentAmount <= 0.0f || ! k.accentOn || ! t->accentOn;

        for (int s = 0; s < length; ++s)
        {
            auto col = juce::Rectangle<float> (area.getX() + w * (float) s, area.getY(), w, area.getHeight()).reduced (1.0f, 0.0f);
            g.setColour ((s / stepsPerBeat (k)) % 2 == 0 ? theme::raised.withAlpha (0.5f) : theme::raised.withAlpha (0.35f));
            g.fillRect (col);
            if (s == owner.playingStep)
            {
                g.setColour (theme::text.withAlpha (0.08f));
                g.fillRect (col);
            }
        }

        if (t == nullptr)
        {
            g.setColour (theme::textFaint);
            g.setFont (theme::body (11.5f));
            g.drawText (juce::String::fromUTF8 ("Choisissez une piste : chaque piste a sa propre courbe d'accentuation."),
                        area.reduced (8.0f, 4.0f), juce::Justification::topLeft, true);
            return;
        }

        juce::Path curve;
        for (int s = 0; s < length; ++s)
        {
            const auto x = area.getX() + w * ((float) s + 0.5f);
            const auto y = area.getBottom() - t->accent[(size_t) s] * area.getHeight();
            if (s == 0) curve.startNewSubPath (area.getX(), y);
            curve.lineTo (x, y);
            if (s == length - 1) curve.lineTo (area.getRight(), y);
        }
        auto fill = curve;
        fill.lineTo (area.getRight(), area.getBottom());
        fill.lineTo (area.getX(), area.getBottom());
        fill.closeSubPath();
        g.setGradientFill (juce::ColourGradient (colour.withAlpha (dim ? 0.05f : 0.25f), 0.0f, area.getY(), colour.withAlpha (0.0f), 0.0f, area.getBottom(), false));
        g.fillPath (fill);
        g.setColour (dim ? theme::textFaint : colour);
        g.strokePath (curve, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        if (dim)
        {
            g.setColour (theme::textFaint);
            g.setFont (theme::body (11.5f));
            g.drawText (! t->accentOn ? juce::String::fromUTF8 ("Accentuation coupée pour cette piste (case « A » de sa ligne).")
                                      : juce::String::fromUTF8 ("Dessinez la courbe à la souris, ou partez d'une forme ; montez l'intensité pour l'entendre."),
                        area.reduced (8.0f, 4.0f), juce::Justification::topLeft, true);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! curveArea().contains (e.position) || trackIndex() < 0)
            return;
        owner.kit.beginGesture();
        lastStep = -1;
        draw (e.position);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (trackIndex() >= 0 && curveArea().expanded (0.0f, 30.0f).contains (e.getMouseDownPosition().toFloat()))
            draw (e.position);
    }

    void draw (juce::Point<float> p)
    {
        const auto& k = owner.kit.get();
        const auto area = curveArea();
        const auto length = k.patterns[(size_t) k.editPattern].length;
        const auto step = juce::jlimit (0, length - 1, (int) ((p.x - area.getX()) / (area.getWidth() / (float) length)));
        const auto v = juce::jlimit (0.0f, 1.0f, (area.getBottom() - p.y) / area.getHeight());
        const auto from = lastStep < 0 ? step : lastStep;
        const auto fromValue = lastStep < 0 ? v : lastValue;
        // Remplit les cases sautées quand la souris va vite.
        editTrack ([step, v, from, fromValue] (dko::Track& t)
        {
            const auto a = juce::jmin (from, step), b = juce::jmax (from, step);
            for (int s = a; s <= b; ++s)
            {
                const auto u = b == a ? 1.0f : (float) (s - from) / (float) (step - from);
                t.accent[(size_t) s] = juce::jlimit (0.0f, 1.0f, fromValue + (v - fromValue) * u);
            }
            t.accentShape = -1;               // dessinée à la main
            if (t.accentAmount <= 0.0f)
                t.accentAmount = 0.6f;
        }, true);
        lastStep = step;
        lastValue = v;
    }

    SequencerPage& owner;
    juce::OwnedArray<juce::TextButton> shapeButtons, periodButtons;
    juce::TextButton onButton { "ON" };
    juce::Slider amount;
    int lastStep = -1;
    float lastValue = 0.0f;
    bool syncing = false;
};

//==============================================================================
// Un emplacement d'effet (FX 1 ou FX 2) : plugin chargé, fenêtre, retour, sortie séparée.
class SequencerPage::EffectSlot final : public juce::Component
{
public:
    EffectSlot (SequencerPage& o, int s) : owner (o), slot (s)
    {
        theme::makeChip (loadButton);
        theme::makeChip (openButton);
        theme::makeChip (removeButton);
        loadButton.onClick = [this] { showLoadMenu(); };
        openButton.onClick = [this] { openWindow(); };
        removeButton.onClick = [this] { window.reset(); owner.processor.removeEffect (slot); };
        removeButton.setTooltip ("Retirer l'effet");
        openButton.setTooltip (juce::String::fromUTF8 ("Ouvrir la fenêtre du plugin"));

        setupMini (ret, 0.0, 1.0, 1.0, false, juce::String::fromUTF8 ("Niveau de retour de l'effet"));
        widgets::setColour (ret, theme::accent);
        ret.onDragStart = [this] { owner.kit.beginGesture(); };
        ret.onValueChange = [this] { if (! syncing) owner.kit.editQuiet ([s = slot, v = (float) ret.getValue()] (dko::Kit& k) { k.fx[(size_t) s].ret = v; }); };

        separate.setTooltip (juce::String::fromUTF8 ("Envoie le retour sur la sortie « FX ") + juce::String (slot + 1)
                             + juce::String::fromUTF8 (" » du plugin (à activer dans Ableton : I/O de la piste)"));
        separate.onClick = [this] { owner.kit.edit ([s = slot, on = separate.getToggleState()] (dko::Kit& k) { k.fx[(size_t) s].separate = on; }); };

        for (auto* c : std::initializer_list<juce::Component*> { &loadButton, &openButton, &removeButton, &ret, &separate })
            addAndMakeVisible (c);
    }

    void sync()
    {
        const auto& fx = owner.kit.get().fx[(size_t) slot];
        const auto loaded = owner.processor.getEffect (slot) != nullptr;
        syncing = true;
        if (! ret.isMouseButtonDown())
            ret.setValue (fx.ret, juce::dontSendNotification);
        separate.setToggleState (fx.separate, juce::dontSendNotification);
        syncing = false;
        openButton.setEnabled (loaded);
        removeButton.setEnabled (loaded || fx.path.isNotEmpty());
        if (! loaded)
            window.reset();
        repaint();
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto top = r.removeFromTop (30);
        top.removeFromLeft (44);
        removeButton.setBounds (top.removeFromRight (28).withSizeKeepingCentre (28, 24));
        top.removeFromRight (4);
        openButton.setBounds (top.removeFromRight (58).withSizeKeepingCentre (58, 24));
        top.removeFromRight (4);
        loadButton.setBounds (top.removeFromRight (74).withSizeKeepingCentre (74, 24));
        auto bottom = r.withTrimmedLeft (44).withTrimmedTop (4).withHeight (22);
        separate.setBounds (bottom.removeFromRight (118));
        ret.setBounds (bottom.withTrimmedRight (10));
    }

    void paint (juce::Graphics& g) override
    {
        const auto& fx = owner.kit.get().fx[(size_t) slot];
        const auto loaded = owner.processor.getEffect (slot) != nullptr;
        const auto badge = juce::Rectangle<float> (0.0f, 0.0f, 36.0f, 30.0f);
        g.setColour (theme::accent.withAlpha (0.14f));
        g.fillRoundedRectangle (badge, 9.0f);
        g.setColour (theme::accent.brighter (0.4f));
        g.setFont (theme::bold (11.5f));
        g.drawText ("FX " + juce::String (slot + 1), badge, juce::Justification::centred);

        g.setFont (theme::bold (13.0f));
        g.setColour (loaded ? theme::text : theme::textDim);
        const auto name = loaded ? fx.name
                        : fx.path.isNotEmpty() ? juce::File (fx.path).getFileNameWithoutExtension() + juce::String::fromUTF8 (" (introuvable)")
                                               : juce::String::fromUTF8 ("Aucun effet");
        g.drawText (name, 44, 0, loadButton.getX() - 50, 30, juce::Justification::centredLeft, true);
        g.setFont (theme::body (11.0f));
        g.setColour (theme::textFaint);
        g.drawText ("Retour", 44 - 44, 34, 40, 22, juce::Justification::centredRight);
    }

    static juce::Array<juce::File> standardFolders()
    {
        juce::Array<juce::File> dirs;
       #if JUCE_WINDOWS
        dirs.add (juce::File::getSpecialLocation (juce::File::globalApplicationsDirectory).getChildFile ("Common Files/VST3"));
       #elif JUCE_MAC
        dirs.add (juce::File ("~/Library/Audio/Plug-Ins/VST3"));
        dirs.add (juce::File ("/Library/Audio/Plug-Ins/VST3"));
        dirs.add (juce::File ("~/Library/Audio/Plug-Ins/Components"));
        dirs.add (juce::File ("/Library/Audio/Plug-Ins/Components"));
       #else
        dirs.add (juce::File ("~/.vst3"));
       #endif
        return dirs;
    }

    void showLoadMenu()
    {
        // Liste les fichiers des dossiers standard (sans ouvrir les plugins : aucun scan global).
        found.clear();
        for (auto& dir : standardFolders())
        {
            if (! dir.isDirectory())
                continue;
            for (const auto& entry : juce::RangedDirectoryIterator (dir, true, "*.vst3;*.component", juce::File::findFilesAndDirectories))
            {
                const auto f = entry.getFile();
                if (f.getParentDirectory().hasFileExtension ("vst3;component") || f.getFullPathName().contains (".vst3/") || f.getFullPathName().contains (".vst3\\"))
                    continue;   // fichiers internes d'un paquet
                found.add (f);
                if (found.size() > 400)
                    break;
            }
        }

        juce::PopupMenu m;
        for (int i = 0; i < found.size(); ++i)
            m.addItem (i + 1, found[i].getFileNameWithoutExtension() + (found[i].hasFileExtension ("component") ? "  (AU)" : ""));
        if (found.isEmpty())
            m.addItem (-1, juce::String::fromUTF8 ("Aucun plugin trouvé dans les dossiers habituels"), false);
        m.addSeparator();
        m.addItem (9000, juce::String::fromUTF8 ("Autre fichier…"));

        juce::Component::SafePointer<EffectSlot> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&loadButton).withMaximumNumColumns (3), [safe] (int id)
        {
            if (safe == nullptr || id <= 0)
                return;
            if (id == 9000)
            {
                safe->chooseFile();
                return;
            }
            safe->load (safe->found[id - 1]);
        });
    }

    void chooseFile()
    {
        chooser = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 ("Choisir un plugin d'effet (VST3 ou AU)"),
                                                       standardFolders().isEmpty() ? juce::File() : standardFolders()[0], "*.vst3;*.component");
        juce::Component::SafePointer<EffectSlot> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& fc)
        {
            if (safe == nullptr || fc.getResult() == juce::File())
                return;
            // Un fichier choisi à l'intérieur d'un paquet .vst3 : on remonte au paquet.
            auto f = fc.getResult();
            for (auto p = f; p.getFullPathName().isNotEmpty() && p != p.getParentDirectory(); p = p.getParentDirectory())
                if (p.isDirectory() && p.hasFileExtension ("vst3"))
                    f = p;
            safe->load (f);
        });
    }

    void load (const juce::File& f)
    {
        window.reset();
        const auto error = owner.processor.loadEffect (slot, f);
        if (error.isNotEmpty())
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "FX " + juce::String (slot + 1), error);
        else
            openWindow();
        sync();
    }

    struct PluginWindow final : public juce::DocumentWindow
    {
        PluginWindow (const juce::String& name, juce::AudioProcessorEditor* editor, std::function<void()> close)
            : juce::DocumentWindow (name, theme::panel, juce::DocumentWindow::closeButton), onClose (std::move (close))
        {
            setUsingNativeTitleBar (true);
            setContentOwned (editor, true);
            setResizable (editor->isResizable(), false);
            setAlwaysOnTop (true);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }
        void closeButtonPressed() override   { if (onClose) juce::MessageManager::callAsync (onClose); }
        std::function<void()> onClose;
    };

    void openWindow()
    {
        auto* fx = owner.processor.getEffect (slot);
        if (fx == nullptr)
            return;
        if (window != nullptr)
        {
            window->toFront (true);
            return;
        }
        auto* editor = fx->createEditorIfNeeded();
        if (editor == nullptr)
            editor = new juce::GenericAudioProcessorEditor (*fx);
        juce::Component::SafePointer<EffectSlot> safe (this);
        window = std::make_unique<PluginWindow> ("FX " + juce::String (slot + 1) + "  ·  " + fx->getName(), editor,
                                                 [safe] { if (safe != nullptr) safe->window.reset(); });
    }

    SequencerPage& owner;
    int slot;
    juce::TextButton loadButton { juce::String::fromUTF8 ("Charger…") }, openButton { "Ouvrir" }, removeButton { juce::String::fromUTF8 ("✕") };
    juce::Slider ret;
    juce::ToggleButton separate { juce::String::fromUTF8 ("Sortie séparée") };
    juce::Array<juce::File> found;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<PluginWindow> window;
    bool syncing = false;
};

//==============================================================================
SequencerPage::SequencerPage (PluginProcessor& p, TrackColumn& c)
    : processor (p), kit (p.getKit()), engine (p.getEngine()), column (c)
{
    patternBar = std::make_unique<PatternBar> (*this);
    addAndMakeVisible (*patternBar);
    addAndMakeVisible (rowsArea);
    rowsArea.setInterceptsMouseClicks (false, true);

    accent = std::make_unique<AccentEditor> (*this);
    addAndMakeVisible (*accent);
    for (int s = 0; s < 2; ++s)
        addAndMakeVisible (effects.add (new EffectSlot (*this, s)));

    for (int len : { 3, 4, 6, 8, 12, 16, 18, 24, 32, 36, 48, 64 })
        lengthBox.addItem (juce::String (len) + " pas", len);
    lengthBox.setTooltip (juce::String::fromUTF8 ("Longueur du pattern affiché (en cases)"));

    // 3.3.1 : grille ternaire (3 cases par temps) ; la longueur s'adapte et les coups gardent leur place.
    tripletButton.setClickingTogglesState (false);
    theme::makeChip (tripletButton);
    tripletButton.setTooltip (juce::String::fromUTF8 ("Grille ternaire : 3 cases par temps (triolets) au lieu de 4. La longueur s'adapte (16 → 12) et chaque coup va sur la case la plus proche"));
    tripletButton.onClick = [this]
    {
        const auto& k = kit.get();
        const auto on = ! k.patterns[(size_t) k.editPattern].triplet;
        kit.edit ([on] (dko::Kit& kk) { kk.setTriplet (kk.editPattern, on); });
        page = 0;
        updateLengthBoxes();
        for (auto* r : rows) r->repaint();
    };
    addAndMakeVisible (tripletButton);
    lengthBox.onChange = [this]
    {
        const auto len = lengthBox.getSelectedId();
        if (len > 0 && len != kit.get().patterns[(size_t) kit.get().editPattern].length)
            kit.edit ([len] (dko::Kit& k) { k.patterns[(size_t) k.editPattern].length = len; });
    };
    addAndMakeVisible (lengthBox);

    const std::pair<int, const char*> signatures[] = { { 404, "4/4" }, { 304, "3/4" }, { 504, "5/4" }, { 608, "6/8" }, { 708, "7/8" }, { 1208, "12/8" } };
    for (auto& [id, text] : signatures)
        signatureBox.addItem (text, id);
    signatureBox.setTooltip ("Mesure (regroupement des cases par temps)");
    signatureBox.onChange = [this]
    {
        const auto id = signatureBox.getSelectedId();
        if (id > 0)
            kit.edit ([id] (dko::Kit& k) { k.beatsPerBar = id / 100; k.beatUnit = id % 100; });
    };
    addAndMakeVisible (signatureBox);

    groovesButton.setTooltip (juce::String::fromUTF8 ("Grooves utilisés dans le kit, et import de grooves Ableton (.agr)"));
    groovesButton.onClick = [this] { showGroovePool (groovesButton); };
    addAndMakeVisible (groovesButton);

    kit.addChangeListener (this);
    rebuildRows();
    updateLengthBoxes();
    startTimerHz (30);
}

SequencerPage::~SequencerPage()
{
    dockRow.reset();
    kit.removeChangeListener (this);
}

void SequencerPage::closePluginWindows()
{
    for (auto* e : effects)
        e->window.reset();
}

SequencerPage::Columns SequencerPage::columns() const
{
    Columns c;
    auto x = 16;
    const auto take = [&x] (int w, int gapAfter) { juce::Range<int> r (x, x + w); x += w + gapAfter; return r; };
    c.sound  = take (52, 8);
    c.level  = take (34, 4);
    c.pan    = take (34, 8);
    c.env    = take (64, 8);
    c.pitch  = take (34, 4);
    c.tone   = take (34, 8);
    c.filter = take (58, 6);
    c.vel    = take (34, 6);
    c.play   = take (32, 8);
    c.sends  = take (62, 8);
    c.acc    = take (20, 12);

    const auto right = getWidth() - 16;
    c.nudge  = { right - 34, right };
    c.groove = { right - 34 - 10 - 70, right - 34 - 10 };
    c.grid   = { x, c.groove.getStart() - 16 };
    return c;
}

int SequencerPage::stepsPerPage() const
{
    const auto& k = kit.get();
    const auto length = k.patterns[(size_t) k.editPattern].length;
    const auto base = k.patterns[(size_t) k.editPattern].triplet ? 12 : 16;   // une mesure en 4/4
    const auto width = columns().grid.getLength();
    if (length <= base || length * minStepWidth <= width)
        return juce::jmax (length, 1) <= base ? base : length;
    return base;
}

void SequencerPage::selectPattern (int p)
{
    // Le pattern cliqué est affiché ET joué seul, même si un ordre de lecture existe :
    // on peut le modifier sans réécouter les autres (l'ordre revient d'un clic dessus).
    const auto& k0 = kit.get();
    if (juce::isPositiveAndBelow (p, (int) k0.patterns.size()) && (p != k0.editPattern || (! k0.chain.empty() && ! k0.soloPattern)))
    {
        kit.editQuiet ([p] (dko::Kit& k) { k.editPattern = p; k.soloPattern = ! k.chain.empty(); });
        engine.reanchor();
    }
    page = 0;
    updateLengthBoxes();
    repaint();
}

void SequencerPage::playChainFrom (int c)
{
    const auto& k0 = kit.get();
    if (! juce::isPositiveAndBelow (c, (int) k0.chain.size()))
        return;
    kit.editQuiet ([c] (dko::Kit& k) { k.soloPattern = false; k.chainStart = c; k.editPattern = k.chain[(size_t) c]; });
    engine.reanchor();
    page = 0;
    updateLengthBoxes();
    repaint();
}

void SequencerPage::rebuildRows()
{
    const auto n = (int) kit.get().tracks.size();
    while (rows.size() > n)
        rows.removeLast();
    while (rows.size() < n)
        rowsArea.addAndMakeVisible (rows.add (new Row (*this, rows.size())));

    layoutRows();
    for (auto* r : rows)
        r->sync();
}

void SequencerPage::showDockRow (juce::Component& host, int track, juce::Rectangle<int> bounds)
{
    if (dockRow == nullptr || dockRow->track != track || dockRow->getParentComponent() != &host)
    {
        dockRow = std::make_unique<Row> (*this, track);
        host.addAndMakeVisible (*dockRow);
    }
    dockRow->setBounds (bounds);
    dockRow->sync();
}

void SequencerPage::hideDockRow()
{
    dockRow.reset();
}

int SequencerPage::getDockTrack() const
{
    return dockRow != nullptr ? dockRow->track : -1;
}

void SequencerPage::layoutRows()
{
    for (int i = 0; i < rows.size(); ++i)
        rows[i]->setBounds (0, i * rowHeight - column.getScroll(), rowsArea.getWidth(), rowHeight);
}

void SequencerPage::syncScroll()
{
    layoutRows();
}

void SequencerPage::updateLengthBoxes()
{
    const auto& k = kit.get();
    lengthBox.setSelectedId (k.patterns[(size_t) k.editPattern].length, juce::dontSendNotification);
    if (lengthBox.getSelectedId() != k.patterns[(size_t) k.editPattern].length)
        lengthBox.setText (juce::String (k.patterns[(size_t) k.editPattern].length) + " pas", juce::dontSendNotification);
    tripletButton.setToggleState (k.patterns[(size_t) k.editPattern].triplet, juce::dontSendNotification);
    signatureBox.setSelectedId (k.beatsPerBar * 100 + k.beatUnit, juce::dontSendNotification);

    // Pages de 16 cases quand le pattern est trop long pour la largeur.
    const auto length = k.patterns[(size_t) k.editPattern].length;
    const auto per = stepsPerPage();
    const auto pages = per >= length ? 1 : (length + per - 1) / per;
    page = juce::jlimit (0, pages - 1, page);

    if (pageButtons.size() != (pages > 1 ? pages : 0))
    {
        pageButtons.clear();
        if (pages > 1)
            for (int i = 0; i < pages; ++i)
            {
                auto* b = pageButtons.add (new juce::TextButton (juce::String (i * per + 1) + "-" + juce::String (juce::jmin (length, (i + 1) * per))));
                theme::makeChip (*b);
                b->onClick = [this, i] { page = i; updateLengthBoxes(); for (auto* r : rows) r->repaint(); };
                addAndMakeVisible (b);
            }
        resized();
    }
    for (int i = 0; i < pageButtons.size(); ++i)
        pageButtons[i]->setToggleState (i == page, juce::dontSendNotification);
}

void SequencerPage::changeListenerCallback (juce::ChangeBroadcaster*)
{
    if (rows.size() != (int) kit.get().tracks.size())
        rebuildRows();
    else
        for (auto* r : rows)
            r->sync();
    if (dockRow != nullptr)
    {
        if (juce::isPositiveAndBelow (dockRow->track, (int) kit.get().tracks.size())) dockRow->sync();
        else                                                                        dockRow.reset();
    }

    updateLengthBoxes();
    patternBar->repaint();
    accent->sync();
    for (auto* e : effects)
        e->sync();
    repaint (labels);
}

void SequencerPage::timerCallback()
{
    // Tête de lecture : la case jouée est entourée si c'est le pattern affiché.
    int step = -1, chain = -1;
    if (engine.isRunning())
    {
        const auto& k = kit.get();
        const auto pos = k.locateTick (engine.getCurrentTick());
        chain = k.playsChain() ? pos.chainIndex : -1;
        if (pos.pattern == k.editPattern)
            step = pos.step;
    }

    if (step != playingStep || chain != playingChain)
    {
        playingStep = step;
        playingChain = chain;
        for (auto* r : rows)
            r->repaint();
        if (dockRow != nullptr)
            dockRow->repaint();
        patternBar->repaint();
        accent->repaint();
    }

    for (auto* e : effects)
        if (e->openButton.isEnabled() != (processor.getEffect (e->slot) != nullptr))
            e->sync();
}

void SequencerPage::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    column.setScroll (column.getScroll() - juce::roundToInt (w.deltaY * 220.0f));
}

void SequencerPage::resized()
{
    auto r = getLocalBounds();
    header = r.removeFromTop (headerHeight);
    labels = r.removeFromTop (rowTop - headerHeight);
    bottom = r.removeFromBottom (bottomHeight);
    rowsArea.setBounds (r);
    layoutRows();

    auto h = header.reduced (16, 12);
    signatureBox.setBounds (h.removeFromRight (78));
    h.removeFromRight (8);
    lengthBox.setBounds (h.removeFromRight (98));
    h.removeFromRight (8);
    tripletButton.setBounds (h.removeFromRight (84).reduced (0, 2));
    h.removeFromRight (8);
    groovesButton.setBounds (h.removeFromRight (86));
    for (int i = pageButtons.size(); --i >= 0;)
    {
        h.removeFromRight (6);
        pageButtons[i]->setBounds (h.removeFromRight (58));
    }
    patternBar->setBounds (header.withRight (h.getRight() - 8));
    patternBar->rightLimit = patternBar->getWidth();

    fxArea = bottom.removeFromRight (360);
    accent->setBounds (bottom);
    auto fx = fxArea.reduced (20, 0).withTrimmedTop (44);
    for (auto* e : effects)
    {
        e->setBounds (fx.removeFromTop (56));
        fx.removeFromTop (6);
    }
}

//==============================================================================
void SequencerPage::importGroove (int track)
{
    chooser = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 ("Choisir un groove Ableton (.agr)"),
                                                   juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.agr");
    juce::Component::SafePointer<SequencerPage> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe, track] (const juce::FileChooser& fc)
    {
        if (safe == nullptr || fc.getResult() == juce::File())
            return;
        dko::Groove g;
        if (! dko::Groove::fromAgr (fc.getResult(), g))
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Groove",
                juce::String::fromUTF8 ("Ce fichier ne contient pas de groove lisible."));
            return;
        }
        safe->kit.edit ([g, track] (dko::Kit& k)
        {
            const auto type = k.importGroove (g);
            if (juce::isPositiveAndBelow (track, (int) k.tracks.size()))
            {
                auto& t = k.tracks[(size_t) track];
                t.groove = type;
                t.grooveName = g.name;
                if (t.swing <= 0.0f)
                    t.swing = 1.0f;     // un groove importé s'entend à 100 % par défaut
            }
        });
    });
}

// Petite fenêtre : chaque groove utilisé, et les pistes qui l'utilisent.
class GroovePool final : public juce::Component
{
public:
    GroovePool (SequencerPage& o, KitModel& k) : owner (o), kit (k)
    {
        theme::makeChip (importButton);
        importButton.onClick = [this] { owner.importGroove (-1); };
        addAndMakeVisible (importButton);
        setSize (300, 70 + 22 * juce::jmax (1, (int) entries().size()));
    }

    std::vector<std::pair<juce::String, juce::StringArray>> entries() const
    {
        const auto& k = kit.get();
        std::vector<std::pair<juce::String, juce::StringArray>> out;
        for (auto& t : k.tracks)
        {
            if (t.swing <= 0.0f)
                continue;
            const auto name = k.grooveNameOf (t.groove);
            auto it = std::find_if (out.begin(), out.end(), [&] (auto& e) { return e.first == name; });
            if (it == out.end()) { out.push_back ({ name, {} }); it = out.end() - 1; }
            it->second.add (t.name + " " + juce::String (juce::roundToInt (t.swing * 100.0f)) + " %");
        }
        for (auto& g : k.grooves)
            if (std::none_of (out.begin(), out.end(), [&] (auto& e) { return e.first == g.name; }))
                out.push_back ({ g.name, {} });
        return out;
    }

    void paint (juce::Graphics& g) override
    {
        g.setFont (theme::label());
        g.setColour (theme::textFaint);
        g.drawText ("GROOVES DU KIT", 12, 8, getWidth() - 24, 18, juce::Justification::centredLeft);
        auto y = 32;
        const auto list = entries();
        if (list.empty())
        {
            g.setFont (theme::body (12.0f));
            g.setColour (theme::textDim);
            g.drawText (juce::String::fromUTF8 ("Aucun groove actif pour l'instant."), 12, y, getWidth() - 24, 20, juce::Justification::centredLeft);
        }
        for (auto& [name, tracks] : list)
        {
            g.setFont (theme::bold (12.0f));
            g.setColour (tracks.isEmpty() ? theme::textDim : theme::accent);
            g.drawText (name, 12, y, 120, 20, juce::Justification::centredLeft);
            g.setFont (theme::body (11.0f));
            g.setColour (theme::textDim);
            g.drawFittedText (tracks.isEmpty() ? juce::String::fromUTF8 ("importé, non utilisé") : tracks.joinIntoString (", "),
                              134, y, getWidth() - 146, 20, juce::Justification::centredLeft, 1, 1.0f);
            y += 22;
        }
    }

    void resized() override   { importButton.setBounds (12, getHeight() - 34, getWidth() - 24, 26); }

private:
    SequencerPage& owner;
    KitModel& kit;
    juce::TextButton importButton { juce::String::fromUTF8 ("Importer un groove Ableton (.agr)…") };
};

void SequencerPage::showGroovePool (juce::Component& anchor)
{
    juce::CallOutBox::launchAsynchronously (std::make_unique<GroovePool> (*this, kit), anchor.getScreenBounds(), nullptr);
}

void SequencerPage::paint (juce::Graphics& g)
{
    g.fillAll (theme::background);
    theme::drawLine (g, header.toFloat().removeFromBottom (1.0f));

    // Noms des colonnes, alignés sur les réglages.
    const auto& k = kit.get();
    const auto c = columns();
    g.setFont (theme::label (10.0f));
    g.setColour (theme::textFaint);
    const auto y = labels.getY(), h = labels.getHeight();
    const std::pair<juce::Range<int>, const char*> names[] = {
        { c.sound, "SON" }, { c.level, "NIV." }, { c.pan, "PAN" }, { c.env, "ENV." }, { c.pitch, "HAUT." }, { c.tone, "TON" },
        { c.filter, "FILTRE" }, { c.vel, "VÉLO." }, { c.play, "LECT." }, { c.sends, "ENVOIS" }, { c.acc, "ACC." }, { c.groove, "GROOVE" }, { c.nudge, "DÉCAL." } };
    for (auto& [range, text] : names)
        g.drawText (juce::String::fromUTF8 (text), range.getStart() - 6, y, range.getLength() + 12, h, juce::Justification::centred, false);

    g.drawText (juce::String::fromUTF8 ("SÉQUENCEUR  ·  PATTERN ") + dko::Kit::patternName (k.editPattern)
                    + "  ·  " + juce::String (k.patterns[(size_t) k.editPattern].length) + " PAS",
                c.grid.getStart(), y, c.grid.getLength(), h, juce::Justification::centredLeft, true);
    theme::drawLine (g, labels.toFloat().removeFromBottom (1.0f));

    // Panneau du bas : accentuation | effets.
    theme::drawLine (g, bottom.toFloat().withHeight (1.0f).withY ((float) bottom.getY() - (float) 0));
    theme::drawLine (g, juce::Rectangle<float> ((float) fxArea.getX(), (float) fxArea.getY() + 14.0f, 1.0f, (float) fxArea.getHeight() - 28.0f), true);
    g.setFont (theme::label());
    g.setColour (theme::textFaint);
    g.drawText ("EFFETS", fxArea.getX() + 20, fxArea.getY() + 10, 120, 26, juce::Justification::centredLeft);

    if (k.tracks.empty())
    {
        g.setColour (theme::textDim);
        g.setFont (theme::body (13.0f));
        g.drawText (juce::String::fromUTF8 ("Ajoutez une piste avec « + » dans la colonne de gauche."), rowsArea.getBounds(), juce::Justification::centred);
    }
}
