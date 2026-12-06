#include "SequencerPage.h"
#include "../PluginProcessor.h"

using namespace layout;

namespace
{
    constexpr int headerHeight = 56;
    constexpr int bottomHeight = 166;
    constexpr int minStepWidth = 18;

    juce::Colour trackColour (const dko::Track& t)   { return theme::categoryColour (t.category); }

    int stepsPerBeat (const dko::Kit& k)              { return k.beatUnit == 8 ? 2 : 4; }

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
class SequencerPage::Row final : public juce::Component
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
        mini (swing, 0.0, 1.0, 0.0, false, "Groove : swing des doubles-croches", [] (dko::Track& t, float v) { t.swing = v; });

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
        filter.setBounds (cols.filter.getStart(), cy - 10, cols.filter.getLength(), 20);
        send1.setBounds (cols.sends.getStart() + 12, cy - 17, cols.sends.getLength() - 12, 16);
        send2.setBounds (cols.sends.getStart() + 12, cy + 1, cols.sends.getLength() - 12, 16);
        swing.setBounds (cols.groove.getStart(), cy + 2, cols.groove.getLength(), 16);
    }

    // Zones dessinées à la main (son, enveloppe, lecture, cases).
    juce::Rectangle<int> soundBox() const   { const auto c = owner.columns().sound; return { c.getStart(), getHeight() / 2 - 15, c.getLength(), 30 }; }
    juce::Rectangle<int> envBox() const     { const auto c = owner.columns().env;   return { c.getStart(), getHeight() / 2 - 15, c.getLength(), 30 }; }
    juce::Rectangle<int> reverseBox() const { const auto c = owner.columns().play;  return { c.getStart() + 2, getHeight() / 2 - 17, c.getLength() - 4, 15 }; }
    juce::Rectangle<int> chokeBox() const   { const auto c = owner.columns().play;  return { c.getStart() + 2, getHeight() / 2 + 2, c.getLength() - 4, 15 }; }

    juce::Rectangle<float> stepBox (int visibleIndex, int perPage, int perBeat) const
    {
        const auto c = owner.columns().grid;
        const auto groups = (perPage + perBeat - 1) / perBeat;
        const auto groupGap = 6.0f;
        const auto w = ((float) c.getLength() - groupGap * (float) (groups - 1)) / (float) perPage;
        const auto x = (float) c.getStart() + (float) visibleIndex * w + (float) (visibleIndex / perBeat) * groupGap;
        return juce::Rectangle<float> (x, (float) getHeight() / 2.0f - 16.0f, w, 32.0f).reduced (2.0f, 0.0f);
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
                g.setColour (juce::Colours::white.withAlpha (0.12f));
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

        // Enveloppe : montée (attaque), puis chute jusqu'à la longueur choisie ; deux poignées.
        {
            const auto box = envBox().toFloat();
            const auto ax = box.getX() + box.getWidth() * 0.25f * t.attack;
            const auto dx = ax + (box.getRight() - ax) * t.decay;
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
            g.setColour (juce::Colours::white);
            g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ ax, box.getY() }));
            g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ dx, box.getBottom() - (t.decay >= 0.999f ? 0.75f * box.getHeight() : 0.0f) }));
        }

        // Lecture : inversée (⇆) et groupe de coupure (G1..G4).
        {
            const auto rev = reverseBox().toFloat(), ch = chokeBox().toFloat();
            g.setColour (t.reverse ? c : theme::raised.brighter (0.06f));
            g.fillRoundedRectangle (rev, 4.0f);
            g.setColour (t.reverse ? theme::background : theme::textDim);
            g.setFont (theme::bold (10.5f));
            g.drawText (juce::String::fromUTF8 ("⇆"), rev, juce::Justification::centred);
            g.setColour (t.choke > 0 ? c.withAlpha (0.25f) : theme::raised.brighter (0.06f));
            g.fillRoundedRectangle (ch, 4.0f);
            g.setColour (t.choke > 0 ? c.brighter (0.3f) : theme::textDim);
            g.drawText (t.choke > 0 ? "G" + juce::String (t.choke) : juce::String::fromUTF8 ("G–"), ch, juce::Justification::centred);
        }

        // Envois : petits « 1 » et « 2 » devant les glissières.
        {
            const auto s = owner.columns().sends;
            g.setFont (theme::mono (10.0f));
            g.setColour (theme::textDim);
            g.drawText ("1", s.getStart(), getHeight() / 2 - 17, 10, 16, juce::Justification::centredLeft);
            g.drawText ("2", s.getStart(), getHeight() / 2 + 1, 10, 16, juce::Justification::centredLeft);
        }

        // Groove : nom du réglage au-dessus de la glissière.
        {
            const auto gr = owner.columns().groove;
            g.setFont (theme::body (11.0f));
            g.setColour (t.swing > 0.0f ? theme::text : theme::textDim);
            g.drawText ("Swing 16", gr.getStart(), getHeight() / 2 - 16, gr.getLength(), 16, juce::Justification::centred);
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
                g.setColour (juce::Colours::white.withAlpha (0.02f));
                g.fillRoundedRectangle (box, 5.0f);
                continue;
            }

            const auto v = t.stepAt (k.editPattern, step);
            if (v > 0.0f)
            {
                g.setColour (c.withAlpha (0.35f + 0.65f * v));
                g.fillRoundedRectangle (box, 5.0f);
                // Vélocité : petite barre blanche en bas de la case.
                g.setColour (juce::Colours::white.withAlpha (0.55f));
                g.fillRoundedRectangle (box.removeFromBottom (3.0f).reduced (3.0f, 0.0f).withWidth ((box.getWidth() - 6.0f) * v), 1.0f);
            }
            else
            {
                g.setColour ((step / perBeat) % 2 == 0 ? juce::Colour (0xff1a1b21) : juce::Colour (0xff15161b));
                g.fillRoundedRectangle (box, 5.0f);
            }

            if (step == owner.playingStep)
            {
                g.setColour (juce::Colours::white.withAlpha (0.9f));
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
            owner.engine.trigger (track, 1.0f);
            return;
        }

        if (reverseBox().contains (p))
        {
            owner.kit.edit ([i = track] (dko::Kit& kk) { kk.tracks[(size_t) i].reverse = ! kk.tracks[(size_t) i].reverse; });
            return;
        }

        if (chokeBox().contains (p))
        {
            owner.kit.edit ([i = track] (dko::Kit& kk) { auto& c = kk.tracks[(size_t) i].choke; c = (c + 1) % 5; });
            return;
        }

        if (envBox().expanded (4, 8).contains (p))
        {
            const auto& t = k.tracks[(size_t) track];
            const auto box = envBox().toFloat();
            const auto ax = box.getX() + box.getWidth() * 0.25f * t.attack;
            const auto dx = ax + (box.getRight() - ax) * t.decay;
            mode = std::abs ((float) p.x - ax) < std::abs ((float) p.x - dx) && (float) p.y < box.getCentreY() ? Mode::attack : Mode::decay;
            startValue = mode == Mode::attack ? t.attack : t.decay;
            startCurve = t.curve;
            owner.kit.beginGesture();
            return;
        }

        const auto step = stepAt (p);
        if (step < 0 || step >= k.patterns[(size_t) k.editPattern].length)
            return;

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

        if (mode == Mode::attack || mode == Mode::decay)
        {
            const auto dxPix = (float) e.getDistanceFromDragStartX(), dyPix = (float) e.getDistanceFromDragStartY();
            const auto value = juce::jlimit (0.0f, 1.0f, startValue + dxPix / (float) envBox().getWidth() * (mode == Mode::attack ? 2.0f : 1.0f));
            const auto curve = juce::jlimit (0.0f, 1.0f, startCurve + dyPix / 60.0f);
            const auto isAttack = mode == Mode::attack;
            owner.kit.editQuiet ([i = track, value, curve, isAttack] (dko::Kit& kk)
            {
                auto& t = kk.tracks[(size_t) i];
                if (isAttack) t.attack = value;
                else        { t.decay = value; t.curve = curve; }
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
        if (envBox().expanded (4, 8).contains (e.getPosition()))
            owner.kit.edit ([i = track] (dko::Kit& k) { auto& t = k.tracks[(size_t) i]; t.attack = 0.0f; t.decay = 1.0f; t.curve = 0.5f; });
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        owner.mouseWheelMove (e.getEventRelativeTo (&owner), w);
    }

    void setStep (int step, float v)
    {
        owner.kit.editQuiet ([i = track, step, v] (dko::Kit& k)
        {
            auto& steps = k.tracks[(size_t) i].steps;
            if (juce::isPositiveAndBelow (k.editPattern, (int) steps.size()) && juce::isPositiveAndBelow (step, dko::Kit::maxSteps))
                steps[(size_t) k.editPattern][(size_t) step] = v;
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

    enum class Mode { none, stepOn, paintOn, paintOff, velocity, attack, decay };
    Mode mode = Mode::none;
    int downStep = -1, lastStep = -1;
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

        const auto playingPattern = owner.playingChain >= 0 && ! k.chain.empty() && owner.playingChain < (int) k.chain.size() ? k.chain[(size_t) owner.playingChain] : -1;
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
            g.setColour (selected ? juce::Colours::white : (hover == i ? theme::raised.brighter (0.1f) : theme::raised));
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
                g.setColour (juce::Colours::white.withAlpha (hover == 1000 + i ? 0.35f : 0.18f));
                g.fillPath (dashed);
                theme::drawIcon (g, 14, r.withSizeKeepingCentre (12.0f, 12.0f), theme::textDim, 1.6f);
                continue;
            }
            const auto playing = i == owner.playingChain;
            g.setColour (playing ? theme::accent : (hover == 1000 + i ? theme::raised.brighter (0.1f) : theme::raised));
            g.fillRoundedRectangle (r, 7.0f);
            g.setColour (playing ? juce::Colours::white : theme::text);
            g.setFont (theme::bold (12.5f));
            g.drawText (dko::Kit::patternName (chain[(size_t) i]), r, juce::Justification::centred);
        }

        if (dragFrom >= 0 && juce::isPositiveAndBelow (dragFrom, (int) chain.size()))
        {
            const auto r = juce::Rectangle<float> ((float) dragX - chip * 0.5f, (float) getHeight() / 2.0f - chip * 0.5f, (float) chip, (float) chip);
            g.setColour (theme::accent.withAlpha (0.85f));
            g.fillRoundedRectangle (r, 7.0f);
            g.setColour (juce::Colours::white);
            g.drawText (dko::Kit::patternName (chain[(size_t) dragFrom]), r, juce::Justification::centred);
        }

        auto hintX = chainChip ((int) chain.size()).getRight() + 14;
        g.setFont (theme::body (11.5f));
        g.setColour (theme::textFaint);
        g.drawText (chain.empty() ? juce::String::fromUTF8 ("vide : le pattern affiché tourne en boucle")
                                  : juce::String::fromUTF8 ("glisser pour réordonner · clic droit pour retirer"),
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
            setTooltip (p == n ? juce::String::fromUTF8 ("Nouveau pattern (vide) · clic droit : copie du pattern affiché")
                      : p >= 0 ? juce::String::fromUTF8 ("Clic : afficher · clic droit : dupliquer, effacer, supprimer…")
                      : c == (int) owner.kit.get().chain.size() ? juce::String::fromUTF8 ("Ajouter un pattern à l'ordre de lecture")
                      : c >= 0 ? juce::String::fromUTF8 ("Glisser : réordonner · clic droit : retirer") : juce::String());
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
            const auto copy = e.mods.isPopupMenu() ? kit.get().editPattern : -1;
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
                kit.edit ([c] (dko::Kit& k) { k.chain.erase (k.chain.begin() + c); });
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
                owner.selectPattern (kit.get().chain[(size_t) from]);   // clic : afficher ce pattern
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
            else if (id == 2) kit.edit ([p] (dko::Kit& k) { k.chain.push_back (p); });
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
            if (id == 1000) safe->owner.kit.edit ([] (dko::Kit& k) { k.chain.clear(); });
            else            safe->owner.kit.edit ([id] (dko::Kit& k) { k.chain.push_back (id - 1); });
        });
    }

    SequencerPage& owner;
    int hover = -1, dragFrom = -1, dragX = 0;
    bool dragging = false;
    int rightLimit = 0;
};

//==============================================================================
// Accentuation : une valeur par case, dessinée à la souris. Les formes servent de point de départ.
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
            b->onClick = [this, i] { owner.kit.edit ([i, period = period] (dko::Kit& k) { k.applyAccentShape (i, period); if (k.accentAmount <= 0.0f) k.accentAmount = 0.6f; }); };
            addAndMakeVisible (b);
        }

        const char* periods[] = { "1 temps", "2 temps", "1 mesure" };
        for (int i = 0; i < 3; ++i)
        {
            auto* b = periodButtons.add (new juce::TextButton (juce::String::fromUTF8 (periods[i])));
            theme::makeChip (*b);
            b->setClickingTogglesState (false);
            b->onClick = [this, i] { periodIndex = i; updatePeriod(); };
            addAndMakeVisible (b);
        }

        setupMini (amount, 0.0, 1.0, 0.0, false, juce::String::fromUTF8 ("Intensité de l'accentuation (0 : sans effet)"));
        widgets::setColour (amount, theme::accent);
        amount.onDragStart = [this] { owner.kit.beginGesture(); };
        amount.onValueChange = [this]
        {
            if (! syncing)
                owner.kit.editQuiet ([v = (float) amount.getValue()] (dko::Kit& k) { k.accentAmount = v; });
        };
        addAndMakeVisible (amount);
        updatePeriod();
    }

    void updatePeriod()
    {
        const auto& k = owner.kit.get();
        const auto beat = stepsPerBeat (k);
        period = periodIndex == 0 ? beat : periodIndex == 1 ? beat * 2 : beat * k.beatsPerBar;
        for (int i = 0; i < periodButtons.size(); ++i)
            periodButtons[i]->setToggleState (i == periodIndex, juce::dontSendNotification);
    }

    void sync()
    {
        syncing = true;
        if (! amount.isMouseButtonDown())
            amount.setValue (owner.kit.get().accentAmount, juce::dontSendNotification);
        syncing = false;
        updatePeriod();
        repaint();
    }

    juce::Rectangle<float> curveArea() const   { return getLocalBounds().toFloat().withTrimmedTop (46.0f).withTrimmedBottom (14.0f).withTrimmedLeft (16.0f).withTrimmedRight (16.0f); }

    void resized() override
    {
        auto top = getLocalBounds().withHeight (46).reduced (16, 10);
        top.removeFromLeft (118);
        for (auto* b : shapeButtons)
        {
            b->setBounds (top.removeFromLeft (juce::jmax (52, b->getBestWidthForHeight (26) + 10)).withSizeKeepingCentre (b->getWidth(), 26));
            top.removeFromLeft (4);
        }
        top.removeFromLeft (14);
        for (auto* b : periodButtons)
        {
            b->setBounds (top.removeFromLeft (64).withSizeKeepingCentre (64, 26));
            top.removeFromLeft (4);
        }
        top.removeFromLeft (14);
        amount.setBounds (top.removeFromRight (juce::jmin (150, top.getWidth())).withSizeKeepingCentre (juce::jmin (150, top.getWidth()), 20));
    }

    void paint (juce::Graphics& g) override
    {
        const auto& k = owner.kit.get();
        g.setFont (theme::label());
        g.setColour (theme::textFaint);
        g.drawText ("ACCENTUATION", 16, 10, 110, 26, juce::Justification::centredLeft);
        g.setFont (theme::body (11.0f));
        g.setColour (theme::textDim);
        g.drawText (juce::String::fromUTF8 ("Intensité"), amount.getX() - 60, amount.getY(), 56, amount.getHeight(), juce::Justification::centredRight);

        const auto area = curveArea();
        const auto length = k.patterns[(size_t) k.editPattern].length;
        const auto w = area.getWidth() / (float) length;
        const auto dim = k.accentAmount <= 0.0f;

        for (int i = 0; i < length; ++i)
        {
            auto col = juce::Rectangle<float> (area.getX() + w * (float) i, area.getY(), w, area.getHeight()).reduced (1.0f, 0.0f);
            g.setColour ((i / stepsPerBeat (k)) % 2 == 0 ? juce::Colour (0xff15161b) : juce::Colour (0xff121318));
            g.fillRect (col);
            if (i == owner.playingStep)
            {
                g.setColour (juce::Colours::white.withAlpha (0.08f));
                g.fillRect (col);
            }
        }

        juce::Path curve;
        for (int i = 0; i < length; ++i)
        {
            const auto x = area.getX() + w * ((float) i + 0.5f);
            const auto y = area.getBottom() - k.accent[(size_t) i] * area.getHeight();
            if (i == 0) curve.startNewSubPath (area.getX(), y);
            curve.lineTo (x, y);
            if (i == length - 1) curve.lineTo (area.getRight(), y);
        }
        auto fill = curve;
        fill.lineTo (area.getRight(), area.getBottom());
        fill.lineTo (area.getX(), area.getBottom());
        fill.closeSubPath();
        g.setGradientFill (juce::ColourGradient (theme::accent.withAlpha (dim ? 0.05f : 0.25f), 0.0f, area.getY(), theme::accent.withAlpha (0.0f), 0.0f, area.getBottom(), false));
        g.fillPath (fill);
        g.setColour (dim ? theme::textFaint : theme::accent);
        g.strokePath (curve, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        if (dim)
        {
            g.setColour (theme::textFaint);
            g.setFont (theme::body (11.5f));
            g.drawText (juce::String::fromUTF8 ("Dessinez la courbe à la souris, ou partez d'une forme ; montez l'intensité pour l'entendre."),
                        area.reduced (8.0f, 4.0f), juce::Justification::topLeft, true);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! curveArea().contains (e.position))
            return;
        owner.kit.beginGesture();
        lastStep = -1;
        draw (e.position);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (curveArea().expanded (0.0f, 30.0f).contains (e.getMouseDownPosition().toFloat()))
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
        owner.kit.editQuiet ([step, v, from, fromValue] (dko::Kit& kk)
        {
            const auto a = juce::jmin (from, step), b = juce::jmax (from, step);
            for (int s = a; s <= b; ++s)
            {
                const auto u = b == a ? 1.0f : (float) (s - from) / (float) (step - from);
                kk.accent[(size_t) s] = juce::jlimit (0.0f, 1.0f, fromValue + (v - fromValue) * u);
            }
            if (kk.accentAmount <= 0.0f)
                kk.accentAmount = 0.6f;
        });
        lastStep = step;
        lastValue = v;
    }

    SequencerPage& owner;
    juce::OwnedArray<juce::TextButton> shapeButtons, periodButtons;
    juce::Slider amount;
    int periodIndex = 2, period = 16, lastStep = -1;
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

    for (int len : { 4, 8, 12, 16, 24, 32, 48, 64 })
        lengthBox.addItem (juce::String (len) + " pas", len);
    lengthBox.setTooltip (juce::String::fromUTF8 ("Longueur du pattern affiché (en doubles-croches)"));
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

    kit.addChangeListener (this);
    rebuildRows();
    startTimerHz (30);
}

SequencerPage::~SequencerPage()
{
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
    c.sends  = take (62, 16);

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
    const auto width = columns().grid.getLength();
    if (length <= 16 || length * minStepWidth <= width)
        return juce::jmax (length, 1) <= 16 ? 16 : length;
    return 16;
}

void SequencerPage::selectPattern (int p)
{
    if (p != kit.get().editPattern && juce::isPositiveAndBelow (p, (int) kit.get().patterns.size()))
        kit.editQuiet ([p] (dko::Kit& k) { k.editPattern = p; });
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
        const auto pos = k.locate (engine.getCurrentStep());
        chain = k.chain.empty() ? -1 : pos.chainIndex;
        if (pos.pattern == k.editPattern)
            step = pos.step;
    }

    if (step != playingStep || chain != playingChain)
    {
        playingStep = step;
        playingChain = chain;
        for (auto* r : rows)
            r->repaint();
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
        { c.filter, "FILTRE" }, { c.vel, "VÉLO." }, { c.play, "LECT." }, { c.sends, "ENVOIS" }, { c.groove, "GROOVE" }, { c.nudge, "DÉCAL." } };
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
