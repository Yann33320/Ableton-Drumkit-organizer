#include "SampleEditor.h"
#include "../AppState.h"
#include "../core/SampleTools.h"

namespace
{
    constexpr int cardWidth = 1180, cardHeight = 820;
    const char* const stereoNames[] = { "Stéréo", "G ↔ D", "Mono" };

    juce::String formatMs (double ms)
    {
        if (ms >= 1000.0) return juce::String (ms / 1000.0, 2) + " s";
        return juce::String (juce::roundToInt (ms)) + " ms";
    }

    // Courbe de l'enveloppe de hauteur (comme la « Pitch Env » d'un sampler, notre look) :
    // attaque, decay jusqu'au palier (sustain), palier, release. Trois poignées :
    // le sommet (glisser : attaque à l'horizontale, quantité à la verticale), le palier
    // (decay et sustain) et la fin (release). Double-clic : enveloppe remise à zéro.
    class PitchEnvCurve final : public juce::Component
    {
    public:
        PitchEnvCurve (KitModel& k, int i) : kit (k), index (i) {}

        void paint (juce::Graphics& g) override
        {
            const auto* pe = env();
            const auto r = getLocalBounds().toFloat();
            g.setColour (theme::panel);
            g.fillRoundedRectangle (r, theme::smallRadius);
            if (pe == nullptr)
                return;

            const auto pts = points (*pe);
            const auto on = pe->isOn();
            const auto base = pts[0].y;

            g.setColour (theme::text.withAlpha (0.08f));
            g.fillRect (r.getX() + 10.0f, base - 0.5f, r.getWidth() - 20.0f, 1.0f);

            juce::Path curve;
            curve.startNewSubPath (pts[0]);
            curve.lineTo (pts[1]);
            for (int k = 1; k <= 32; ++k)
            {
                const auto f = (float) k / 32.0f;
                const auto v = 1.0f + (pe->sustain - 1.0f) * (1.0f - std::pow (1.0f - f, 3.0f));
                curve.lineTo (pts[1].x + f * (pts[2].x - pts[1].x), yOf (v, *pe));
            }
            curve.lineTo (pts[3]);
            for (int k = 1; k <= 32; ++k)
            {
                const auto f = (float) k / 32.0f;
                curve.lineTo (pts[3].x + f * (pts[4].x - pts[3].x), yOf (pe->sustain * std::pow (1.0f - f, 3.0f), *pe));
            }
            const auto colour = on ? theme::accent : theme::textFaint;
            juce::Path fill (curve);
            fill.lineTo (pts[4].x, base);
            fill.closeSubPath();
            g.setColour (colour.withAlpha (0.12f));
            g.fillPath (fill);
            g.setColour (colour);
            g.strokePath (curve, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            for (int h = 1; h <= 3; ++h)
            {
                const auto p = pts[(size_t) (h == 3 ? 4 : h)];
                const auto hot = h == hover || h == dragging;
                g.setColour (theme::background);
                g.fillRoundedRectangle (juce::Rectangle<float> (12.0f, 12.0f).withCentre (p), 3.0f);
                g.setColour (hot ? theme::text : colour);
                g.drawRoundedRectangle (juce::Rectangle<float> (12.0f, 12.0f).withCentre (p), 3.0f, 2.0f);
            }

            g.setFont (theme::mono (11.0f));
            g.setColour (theme::textDim);
            g.drawText (on ? (pe->amount > 0.0f ? "+" : "") + juce::String (juce::roundToInt (pe->amount)) + " demi-tons"
                           : juce::String::fromUTF8 ("Désactivée : réglez la quantité"),
                        r.reduced (12.0f, 8.0f), juce::Justification::topRight);
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            const auto h = handleAt (e.position);
            if (h != hover) { hover = h; repaint(); }
        }

        void mouseExit (const juce::MouseEvent&) override   { hover = 0; repaint(); }

        void mouseDown (const juce::MouseEvent& e) override
        {
            dragging = handleAt (e.position);
            if (dragging != 0 && env() != nullptr)
            {
                start = *env();
                kit.beginGesture();
            }
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragging == 0 || env() == nullptr)
                return;
            auto pe = start;
            const auto dx = (float) e.getDistanceFromDragStartX(), dy = (float) e.getDistanceFromDragStartY();
            const auto seg = segment();
            const auto shift = [&] (float ms, float maxMs, float lo)
            {
                const auto x = juce::jlimit (0.0f, seg, xOfMs (ms, maxMs, seg) + dx);
                return juce::jlimit (lo, maxMs, msOfX (x, maxMs, seg));
            };
            if (dragging == 1)
            {
                pe.attack = shift (start.attack, 2000.0f, 0.0f);
                if (std::abs (dy) > 2.0f)
                    pe.amount = juce::jlimit (-48.0f, 48.0f, std::round (start.amount - dy * 0.25f));
            }
            else if (dragging == 2)
            {
                pe.decay = shift (start.decay, 5000.0f, 1.0f);
                const auto h = juce::jmax (1.0f, getHeight() - 36.0f);
                pe.sustain = juce::jlimit (0.0f, 1.0f, start.sustain - (start.amount < 0.0f ? -dy : dy) / h);
            }
            else
            {
                pe.release = shift (start.release, 5000.0f, 1.0f);
            }
            const auto i = index;
            kit.editQuiet ([i, pe] (dko::Kit& k) { if (juce::isPositiveAndBelow (i, (int) k.tracks.size())) k.tracks[(size_t) i].pitchEnv = pe; });
        }

        void mouseUp (const juce::MouseEvent&) override    { dragging = 0; repaint(); }

        void mouseDoubleClick (const juce::MouseEvent&) override
        {
            const auto i = index;
            kit.edit ([i] (dko::Kit& k) { if (juce::isPositiveAndBelow (i, (int) k.tracks.size())) k.tracks[(size_t) i].pitchEnv = {}; });
        }

    private:
        const dko::Track::PitchEnv* env() const
        {
            const auto& t = kit.get().tracks;
            return juce::isPositiveAndBelow (index, (int) t.size()) ? &t[(size_t) index].pitchEnv : nullptr;
        }

        float segment() const      { return (getWidth() - 24.0f) * 0.27f; }
        static float xOfMs (float ms, float maxMs, float seg)   { return seg * std::log10 (1.0f + ms) / std::log10 (1.0f + maxMs); }
        static float msOfX (float x, float maxMs, float seg)    { return std::pow (10.0f, x / seg * std::log10 (1.0f + maxMs)) - 1.0f; }

        float yOf (float v, const dko::Track::PitchEnv& pe) const
        {
            const auto top = 26.0f, bottom = getHeight() - 10.0f;
            return pe.amount < 0.0f ? top + v * (bottom - top) : bottom - v * (bottom - top);
        }

        std::array<juce::Point<float>, 5> points (const dko::Track::PitchEnv& pe) const
        {
            const auto seg = segment();
            const auto x0 = 12.0f;
            const auto x1 = x0 + xOfMs (pe.attack, 2000.0f, seg);
            const auto x2 = x1 + xOfMs (pe.decay, 5000.0f, seg);
            const auto x3 = x2 + (getWidth() - 24.0f) * 0.19f;
            const auto x4 = x3 + xOfMs (pe.release, 5000.0f, seg);
            return { { { x0, yOf (0.0f, pe) }, { x1, yOf (1.0f, pe) }, { x2, yOf (pe.sustain, pe) },
                       { x3, yOf (pe.sustain, pe) }, { x4, yOf (0.0f, pe) } } };
        }

        int handleAt (juce::Point<float> p) const
        {
            const auto* pe = env();
            if (pe == nullptr) return 0;
            const auto pts = points (*pe);
            if (p.getDistanceFrom (pts[1]) < 10.0f) return 1;
            if (p.getDistanceFrom (pts[2]) < 10.0f) return 2;
            if (p.getDistanceFrom (pts[4]) < 10.0f) return 3;
            return 0;
        }

        KitModel& kit;
        int index;
        int hover = 0, dragging = 0;
        dko::Track::PitchEnv start;
    };
}

SampleEditor::SampleEditor (KitModel& k, SequencerEngine& e, AppState& s, int track)
    : kit (k), engine (e), state (s), index (track)
{
    setWantsKeyboardFocus (true);

    for (auto* b : { &heartButton, &folderButton, &closeButton })
        addAndMakeVisible (*b);
    heartButton.setTooltip ("Favori");
    folderButton.setTooltip ("Ouvrir le dossier du son");
    closeButton.setTooltip ("Fermer (Échap)");
    heartButton.activeColour = theme::red;
    heartButton.onClick = [this]
    {
        if (const auto* t = this->track(); t != nullptr && t->sample.isNotEmpty())
            state.setFavourite (t->sample, ! state.isFavourite (t->sample));
        sync();
    };
    folderButton.onClick = [this]
    {
        if (const auto* t = this->track(); t != nullptr && t->sample.isNotEmpty())
            juce::File (t->sample).revealToUser();
    };
    closeButton.onClick = [this] { if (onClose) onClose(); };

    for (int i = 0; i < 3; ++i)
    {
        stereoButtons[i].setButtonText (juce::String::fromUTF8 (stereoNames[i]));
        theme::makeChip (stereoButtons[i]);
        stereoButtons[i].onClick = [this, i] { editTrack ([i] (dko::Track::Edit& ed, dko::Track&) { ed.stereo = i; }, false); };
        addAndMakeVisible (stereoButtons[i]);
    }
    stereoButtons[1].setTooltip ("Échange les canaux gauche et droite");
    stereoButtons[2].setTooltip ("Les deux canaux mélangés");

    for (auto* b : { &invertButton, &reverseButton, &oneShotButton, &loopButton, &snapButton })
    {
        theme::makeChip (*b);
        addAndMakeVisible (*b);
    }
    invertButton.setTooltip ("Inversion de phase");
    reverseButton.setTooltip ("Lecture à l'envers");
    oneShotButton.setTooltip ("Le son est joué une fois, du début à la fin");
    loopButton.setTooltip ("Comme un sampler : le son part du début, puis répète la boucle tant que la note est tenue");
    snapButton.setTooltip ("Les marqueurs se calent sur les passages à zéro (pas de clic)");

    invertButton.onClick  = [this] { editTrack ([] (dko::Track::Edit& ed, dko::Track&) { ed.invert = ! ed.invert; }, false); };
    reverseButton.onClick = [this] { editTrack ([] (dko::Track::Edit&, dko::Track& t) { t.reverse = ! t.reverse; }, false); };
    oneShotButton.onClick = [this] { editTrack ([] (dko::Track::Edit& ed, dko::Track&) { ed.loop = false; }, false); };
    loopButton.onClick    = [this]
    {
        editTrack ([] (dko::Track::Edit& ed, dko::Track&)
        {
            ed.loop = true;
            if (ed.loopStart < ed.start || ed.loopStart >= ed.end) ed.loopStart = ed.start + (ed.end - ed.start) * 0.5f;
            if (ed.loopEnd <= ed.loopStart || ed.loopEnd > ed.end) ed.loopEnd = ed.end;
        }, false);
    };
    snapButton.onClick    = [this] { editTrack ([] (dko::Track::Edit& ed, dko::Track&) { ed.snap = ! ed.snap; }, false); };

    theme::makeChip (silenceButton);
    silenceButton.setTooltip ("Place le marqueur de début là où le son commence vraiment");
    silenceButton.onClick = [this]
    {
        const auto* t = this->track();
        const auto data = t != nullptr ? kit.sampleOf (t->sample) : nullptr;
        if (data == nullptr || data->forward.getNumSamples() == 0)
            return;
        const auto n = data->forward.getNumSamples();
        auto first = n;
        for (int c = 0; c < data->forward.getNumChannels(); ++c)
            first = juce::jmin (first, dko::sampletools::firstSoundSample (data->forward.getReadPointer (c), n));
        if (first >= n) first = 0;
        const auto frac = snapped ((float) first / (float) n);
        editTrack ([frac] (dko::Track::Edit& ed, dko::Track&) { ed.start = juce::jmin (frac, ed.end - 0.001f); }, false);
    };
    addAndMakeVisible (silenceButton);

    theme::makePrimary (playButton);
    playButton.setTooltip ("Maintenir pour écouter (en mode Boucle, la boucle tourne tant que le bouton est enfoncé)");
    playButton.onStateChange = [this]
    {
        const auto down = playButton.isDown();
        if (down && ! held)       { held = true;  engine.trigger (index, 1.0f); }
        else if (! down && held)  { held = false; engine.release (index); }
    };
    addAndMakeVisible (playButton);

    const auto setup = [this] (juce::Slider& sl, double lo, double hi, double mid, const juce::String& suffix)
    {
        sl.setSliderStyle (juce::Slider::LinearHorizontal);
        sl.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        sl.setRange (lo, hi, 0.1);
        if (mid > lo) sl.setSkewFactorFromMidPoint (mid);
        sl.setTextValueSuffix (suffix);
        sl.setPopupDisplayEnabled (true, true, this);
        sl.onDragStart = [this] { kit.beginGesture(); };
        addAndMakeVisible (sl);
    };
    setup (fadeIn, 0.0, 500.0, 50.0, " ms");
    setup (fadeOut, 0.0, 2000.0, 200.0, " ms");
    setup (volume, -24.0, 12.0, 0.0, " dB");
    fadeIn.setDoubleClickReturnValue (true, 0.0);
    fadeOut.setDoubleClickReturnValue (true, 0.0);
    volume.setDoubleClickReturnValue (true, 0.0);
    fadeIn.onValueChange  = [this] { if (! syncing) { const auto v = (float) fadeIn.getValue();  editTrack ([v] (dko::Track::Edit& ed, dko::Track&) { ed.fadeIn = v; }, true); } };
    fadeOut.onValueChange = [this] { if (! syncing) { const auto v = (float) fadeOut.getValue(); editTrack ([v] (dko::Track::Edit& ed, dko::Track&) { ed.fadeOut = v; }, true); } };
    volume.onValueChange  = [this] { if (! syncing) { const auto v = (float) volume.getValue();  editTrack ([v] (dko::Track::Edit& ed, dko::Track&) { ed.gain = v; }, true); } };

    // Accordeur : transposition (demi-tons) et Detune (centièmes), comme dans un sampler.
    const auto setupPitch = [this] (juce::Slider& sl, double lo, double hi, double step)
    {
        sl.setSliderStyle (juce::Slider::LinearHorizontal);
        sl.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        sl.setRange (lo, hi, step);
        sl.setDoubleClickReturnValue (true, 0.0);
        sl.onDragStart = [this] { kit.beginGesture(); };
        addAndMakeVisible (sl);
    };
    setupPitch (transpose, -24.0, 24.0, 1.0);
    setupPitch (detune, -50.0, 50.0, 1.0);
    transpose.onValueChange = [this] { if (! syncing) { const auto v = (float) transpose.getValue(); editTrack ([v] (dko::Track::Edit&, dko::Track& t) { t.pitch = v; }, true); } };
    detune.onValueChange    = [this] { if (! syncing) { const auto v = (float) detune.getValue();    editTrack ([v] (dko::Track::Edit&, dko::Track& t) { t.detune = v; }, true); } };
    theme::makeChip (tuneButton);
    tuneButton.setTooltip ("Règle la transposition et le Detune pour que le son tombe juste sur la note la plus proche");
    tuneButton.onClick = [this] { tuneToNearest(); };
    addAndMakeVisible (tuneButton);

    // Enveloppe de hauteur.
    envCurve = std::make_unique<PitchEnvCurve> (kit, index);
    addAndMakeVisible (*envCurve);
    const auto setupEnv = [this] (juce::Slider& sl, double lo, double hi, double mid, double def, double step,
                                  std::function<void (dko::Track::PitchEnv&, float)> set)
    {
        sl.setSliderStyle (juce::Slider::LinearHorizontal);
        sl.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        sl.setRange (lo, hi, step);
        if (mid > lo) sl.setSkewFactorFromMidPoint (mid);
        sl.setDoubleClickReturnValue (true, def);
        sl.onDragStart = [this] { kit.beginGesture(); };
        sl.onValueChange = [this, &sl, set]
        {
            if (syncing) return;
            const auto v = (float) sl.getValue();
            editTrack ([v, set] (dko::Track::Edit&, dko::Track& t) { set (t.pitchEnv, v); }, true);
        };
        addAndMakeVisible (sl);
    };
    setupEnv (envAmount, -48.0, 48.0, 0.0, 0.0, 1.0, [] (dko::Track::PitchEnv& p, float v) { p.amount = v; });
    setupEnv (envAttack, 0.0, 2000.0, 100.0, 0.0, 0.1, [] (dko::Track::PitchEnv& p, float v) { p.attack = v; });
    setupEnv (envDecay, 1.0, 5000.0, 300.0, 120.0, 0.1, [] (dko::Track::PitchEnv& p, float v) { p.decay = v; });
    setupEnv (envSustain, 0.0, 1.0, 0.0, 0.0, 0.01, [] (dko::Track::PitchEnv& p, float v) { p.sustain = v; });
    setupEnv (envRelease, 1.0, 5000.0, 300.0, 50.0, 0.1, [] (dko::Track::PitchEnv& p, float v) { p.release = v; });

    kit.addChangeListener (this);
    sync();
}

SampleEditor::~SampleEditor()
{
    if (held)
        engine.release (index);
    kit.removeChangeListener (this);
}

const dko::Track* SampleEditor::track() const
{
    const auto& tracks = kit.get().tracks;
    return juce::isPositiveAndBelow (index, (int) tracks.size()) ? &tracks[(size_t) index] : nullptr;
}

void SampleEditor::editTrack (std::function<void (dko::Track::Edit&, dko::Track&)> fn, bool quiet)
{
    if (track() == nullptr)
        return;
    const auto i = index;
    const auto apply = [fn, i] (dko::Kit& k)
    {
        if (juce::isPositiveAndBelow (i, (int) k.tracks.size()))
            fn (k.tracks[(size_t) i].edit, k.tracks[(size_t) i]);
    };
    if (quiet) kit.editQuiet (apply);
    else       kit.edit (apply);
}

void SampleEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    if (track() == nullptr)
    {
        if (onClose) onClose();
        return;
    }
    sync();
}

void SampleEditor::sync()
{
    const auto* t = track();
    if (t == nullptr)
        return;

    const juce::ScopedValueSetter<bool> svs (syncing, true);
    const auto& ed = t->edit;
    for (int i = 0; i < 3; ++i)
        stereoButtons[i].setToggleState (ed.stereo == i, juce::dontSendNotification);
    invertButton.setToggleState (ed.invert, juce::dontSendNotification);
    reverseButton.setToggleState (t->reverse, juce::dontSendNotification);
    oneShotButton.setToggleState (! ed.loop, juce::dontSendNotification);
    loopButton.setToggleState (ed.loop, juce::dontSendNotification);
    snapButton.setToggleState (ed.snap, juce::dontSendNotification);
    fadeIn.setValue (ed.fadeIn, juce::dontSendNotification);
    fadeOut.setValue (ed.fadeOut, juce::dontSendNotification);
    volume.setValue (ed.gain, juce::dontSendNotification);
    transpose.setValue (t->pitch, juce::dontSendNotification);
    detune.setValue (t->detune, juce::dontSendNotification);
    envAmount.setValue (t->pitchEnv.amount, juce::dontSendNotification);
    envAttack.setValue (t->pitchEnv.attack, juce::dontSendNotification);
    envDecay.setValue (t->pitchEnv.decay, juce::dontSendNotification);
    envSustain.setValue (t->pitchEnv.sustain, juce::dontSendNotification);
    envRelease.setValue (t->pitchEnv.release, juce::dontSendNotification);
    tuneButton.setEnabled (pitchHz > 0.0);
    if (envCurve != nullptr) envCurve->repaint();

    const auto fav = t->sample.isNotEmpty() && state.isFavourite (t->sample);
    heartButton.setToggleState (fav, juce::dontSendNotification);
    heartButton.icon = fav ? 11 : 10;
    heartButton.setEnabled (t->sample.isNotEmpty());
    folderButton.setEnabled (t->sample.isNotEmpty());
    silenceButton.setEnabled (t->sample.isNotEmpty());

    // Résumé de la forme d'onde et hauteur, recalculés quand le son ou son début changent.
    const auto data = kit.sampleOf (t->sample);
    if (data != peaksOf)
    {
        peaksOf = data;
        peaks.clear();
        if (data != nullptr)
        {
            const auto n = data->forward.getNumSamples();
            const auto numBuckets = (n + bucket - 1) / bucket;
            peaks.assign ((size_t) numBuckets * 2, 0.0f);
            for (int b = 0; b < numBuckets; ++b)
            {
                float lo = 0.0f, hi = 0.0f;
                for (int c = 0; c < data->forward.getNumChannels(); ++c)
                {
                    const auto range = juce::FloatVectorOperations::findMinAndMax (data->forward.getReadPointer (c, b * bucket),
                                                                                   juce::jmin (bucket, n - b * bucket));
                    lo = juce::jmin (lo, range.getStart());
                    hi = juce::jmax (hi, range.getEnd());
                }
                peaks[(size_t) b * 2] = lo;
                peaks[(size_t) b * 2 + 1] = hi;
            }
        }
    }
    if (data != analysed || ! juce::approximatelyEqual (analysedStart, ed.start))
        analysePitch();
    tuneButton.setEnabled (pitchHz > 0.0);

    repaint();
}

void SampleEditor::tuneToNearest()
{
    const auto* t = track();
    if (t == nullptr || pitchHz <= 0.0)
        return;
    // Note la plus proche du son tel qu'il sonne, puis écart total à combler depuis le son brut.
    const auto now = pitchHz * std::pow (2.0, ((double) t->pitch + (double) t->detune * 0.01) / 12.0);
    int note = 0;
    const auto cents = dko::sampletools::centsFromNearest (now, kit.get().tuning, note);
    const auto total = (double) t->pitch + (double) t->detune * 0.01 - cents * 0.01;   // demi-tons
    auto semis = std::round (total);
    auto rest = std::round ((total - semis) * 100.0);
    semis = juce::jlimit (-24.0, 24.0, semis);
    rest = juce::jlimit (-50.0, 50.0, rest);
    const auto p = (float) semis, d = (float) rest;
    editTrack ([p, d] (dko::Track::Edit&, dko::Track& tr) { tr.pitch = p; tr.detune = d; }, false);
}

void SampleEditor::analysePitch()
{
    const auto* t = track();
    analysed = t != nullptr ? kit.sampleOf (t->sample) : nullptr;
    analysedStart = t != nullptr ? t->edit.start : -1.0f;
    pitchHz = 0.0;
    if (analysed == nullptr || analysed->forward.getNumSamples() == 0)
        return;

    // Mono, à partir du début choisi + 20 ms (on évite l'attaque), sur au plus 0,4 s.
    const auto& buf = analysed->forward;
    const auto n = buf.getNumSamples();
    // Sons longs (808, kicks avec glissement) : on attend la fin du glissement de hauteur.
    const auto skip = (double) n / analysed->rate > 0.3 ? 0.1 : 0.02;
    const auto from = juce::jmin (n - 1, (int) (analysedStart * (float) n) + (int) (skip * analysed->rate));
    const auto length = juce::jmin (n - from, (int) (0.4 * analysed->rate));
    if (length < 1024)
        return;
    std::vector<float> mono ((size_t) length, 0.0f);
    for (int c = 0; c < buf.getNumChannels(); ++c)
        juce::FloatVectorOperations::add (mono.data(), buf.getReadPointer (c, from), length);
    pitchHz = dko::sampletools::detectPitch (mono.data(), length, analysed->rate);
}

float SampleEditor::snapped (float fraction) const
{
    const auto* t = track();
    const auto data = t != nullptr ? kit.sampleOf (t->sample) : nullptr;
    fraction = juce::jlimit (0.0f, 1.0f, fraction);
    if (t == nullptr || ! t->edit.snap || data == nullptr || data->forward.getNumSamples() == 0)
        return fraction;
    const auto n = data->forward.getNumSamples();
    const auto pos = dko::sampletools::nearestZeroCrossing (data->forward.getReadPointer (0), n, (int) (fraction * (float) n));
    return (float) pos / (float) n;
}

//==============================================================================
juce::Rectangle<int> SampleEditor::card() const
{
    return getLocalBounds().withSizeKeepingCentre (juce::jmin (cardWidth, getWidth() - 40), juce::jmin (cardHeight, getHeight() - 40));
}

juce::Rectangle<float> SampleEditor::waveArea() const
{
    auto r = card().toFloat().reduced (32.0f, 0.0f);
    return r.withY ((float) card().getY() + 88.0f).withHeight (220.0f);
}

juce::Rectangle<float> SampleEditor::overviewArea() const
{
    return waveArea().withY (waveArea().getBottom() + 26.0f).withHeight (30.0f);
}

juce::Rectangle<float> SampleEditor::tunerArea() const
{
    const auto top = overviewArea().getBottom() + 26.0f;
    auto r = card().toFloat().reduced (32.0f, 0.0f).withTop (top).withBottom ((float) card().getBottom() - 26.0f);
    return r.removeFromRight (300.0f);
}

juce::Rectangle<float> SampleEditor::referenceBox() const
{
    return tunerArea().reduced (16.0f, 12.0f).removeFromBottom (28.0f).removeFromRight (120.0f);
}

float SampleEditor::xOf (float fraction) const
{
    const auto w = waveArea();
    return w.getX() + (float) (((double) fraction - viewStart) / (viewEnd - viewStart)) * w.getWidth();
}

float SampleEditor::fractionAt (float x) const
{
    const auto w = waveArea();
    return (float) juce::jlimit (0.0, 1.0, viewStart + (double) ((x - w.getX()) / w.getWidth()) * (viewEnd - viewStart));
}

SampleEditor::Marker SampleEditor::markerAt (juce::Point<float> p) const
{
    if (overviewArea().contains (p))   return Marker::overview;
    if (referenceBox().contains (p))   return Marker::reference;

    const auto* t = track();
    const auto w = waveArea();
    if (t == nullptr || ! w.expanded (0.0f, 14.0f).contains (p))
        return Marker::none;

    const auto& ed = t->edit;
    const auto near = [&] (float f) { return std::abs (xOf (f) - p.x) < 7.0f; };

    // Drapeaux : début en haut, fin en bas ; boucle au milieu.
    if (ed.loop)
    {
        if (near (ed.loopStart) && std::abs (p.y - w.getCentreY()) < w.getHeight() * 0.35f) return Marker::loopStart;
        if (near (ed.loopEnd)   && std::abs (p.y - w.getCentreY()) < w.getHeight() * 0.35f) return Marker::loopEnd;
    }
    if (near (ed.start)) return Marker::start;
    if (near (ed.end))   return Marker::end;
    if (ed.loop)
    {
        if (near (ed.loopStart)) return Marker::loopStart;
        if (near (ed.loopEnd))   return Marker::loopEnd;
    }
    return Marker::none;
}

//==============================================================================
void SampleEditor::resized()
{
    const auto c = card();
    auto head = juce::Rectangle<int> (c.getX() + 32, c.getY() + 24, c.getWidth() - 64, 40);
    closeButton.setBounds (head.removeFromRight (40));
    head.removeFromRight (10);
    folderButton.setBounds (head.removeFromRight (40));
    head.removeFromRight (8);
    heartButton.setBounds (head.removeFromRight (40));

    const auto top = (int) overviewArea().getBottom() + 26;
    auto r = juce::Rectangle<int> (c.getX() + 32, top, c.getWidth() - 64 - 300 - 32, c.getBottom() - 26 - top);

    auto row1 = r.removeFromTop (34);
    oneShotButton.setBounds (row1.removeFromLeft (92));
    row1.removeFromLeft (6);
    loopButton.setBounds (row1.removeFromLeft (84));
    row1.removeFromLeft (18);
    snapButton.setBounds (row1.removeFromLeft (70));
    row1.removeFromLeft (6);
    reverseButton.setBounds (row1.removeFromLeft (110));
    row1.removeFromLeft (6);
    silenceButton.setBounds (row1.removeFromLeft (juce::jmin (row1.getWidth(), 240)));

    r.removeFromTop (30);
    auto row2 = r.removeFromTop (30);
    const auto third = (row2.getWidth() - 40) / 3;
    fadeIn.setBounds (row2.removeFromLeft (third));
    row2.removeFromLeft (20);
    fadeOut.setBounds (row2.removeFromLeft (third));
    row2.removeFromLeft (20);
    volume.setBounds (row2);

    r.removeFromTop (14);
    auto row3 = r.removeFromTop (40);
    playButton.setBounds (row3.removeFromRight (150));
    row3 = row3.withSizeKeepingCentre (row3.getWidth(), 34);
    for (int i = 0; i < 3; ++i)
    {
        stereoButtons[i].setBounds (row3.removeFromLeft (i == 0 ? 80 : 70));
        row3.removeFromLeft (6);
    }
    row3.removeFromLeft (12);
    invertButton.setBounds (row3.removeFromLeft (44));

    // Enveloppe de hauteur : courbe à gauche, réglages à droite.
    r.removeFromTop (24);
    envArea = r;
    auto envBody = r.withTrimmedTop (22);
    envCurve->setBounds (envBody.removeFromLeft (envBody.getWidth() - 320 - 24));
    envBody.removeFromLeft (24);
    const auto rowH = envBody.getHeight() / 5;
    int k = 0;
    for (auto* sl : { &envAmount, &envAttack, &envDecay, &envSustain, &envRelease })
        sl->setBounds (envBody.getX(), envBody.getY() + rowH * k++ + rowH - 24, envBody.getWidth(), 20);

    // Accordeur : transposition, Detune, bouton Accorder.
    const auto tu = tunerArea().toNearestInt().reduced (16, 12);
    transpose.setBounds (tu.getX(), tu.getY() + 214, tu.getWidth(), 20);
    detune.setBounds (tu.getX(), tu.getY() + 262, tu.getWidth(), 20);
    tuneButton.setBounds (tu.getX(), tu.getBottom() - 28, tu.getWidth() - 130, 28);
}

void SampleEditor::drawWave (juce::Graphics& g, juce::Rectangle<float> area, double from, double to, juce::Colour colour) const
{
    if (peaksOf == nullptr || peaks.empty())
        return;
    const auto& buf = peaksOf->forward;
    const auto n = buf.getNumSamples();
    const auto width = juce::jmax (1, (int) area.getWidth());
    const auto perPixel = (to - from) * n / width;
    const auto mid = area.getCentreY(), half = area.getHeight() * 0.48f;

    juce::Path p;
    std::vector<float> lows ((size_t) width), highs ((size_t) width);
    for (int x = 0; x < width; ++x)
    {
        auto a = (int) ((from + (to - from) * x / width) * n);
        auto b = juce::jmax (a + 1, (int) ((from + (to - from) * (x + 1) / width) * n));
        a = juce::jlimit (0, n - 1, a);
        b = juce::jlimit (a + 1, n, b);
        float lo = 0.0f, hi = 0.0f;
        if (perPixel >= bucket)
        {
            for (auto k = a / bucket; k <= (b - 1) / bucket && (size_t) k * 2 + 1 < peaks.size(); ++k)
            {
                lo = juce::jmin (lo, peaks[(size_t) k * 2]);
                hi = juce::jmax (hi, peaks[(size_t) k * 2 + 1]);
            }
        }
        else
        {
            for (int c = 0; c < buf.getNumChannels(); ++c)
            {
                const auto range = juce::FloatVectorOperations::findMinAndMax (buf.getReadPointer (c, a), b - a);
                lo = juce::jmin (lo, range.getStart());
                hi = juce::jmax (hi, range.getEnd());
            }
        }
        lows[(size_t) x] = lo;
        highs[(size_t) x] = hi;
    }

    p.startNewSubPath (area.getX(), mid - highs[0] * half);
    for (int x = 1; x < width; ++x)
        p.lineTo (area.getX() + (float) x, mid - juce::jmin (1.0f, highs[(size_t) x]) * half);
    for (int x = width - 1; x >= 0; --x)
        p.lineTo (area.getX() + (float) x, mid - juce::jmax (-1.0f, lows[(size_t) x]) * half - 0.5f);
    p.closeSubPath();
    g.setColour (colour);
    g.fillPath (p);
}

void SampleEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.6f));
    const auto c = card().toFloat();
    g.setColour (theme::background);
    g.fillRoundedRectangle (c, theme::mediaRadius);
    g.setColour (theme::text.withAlpha (0.1f));
    g.drawRoundedRectangle (c.reduced (0.5f), theme::mediaRadius, 1.0f);

    const auto* t = track();
    if (t == nullptr)
        return;
    const auto& ed = t->edit;
    const auto colour = theme::categoryColour (t->category);

    // En-tête : nom du fichier, piste, durée.
    auto head = juce::Rectangle<float> (c.getX() + 32.0f, c.getY() + 22.0f, c.getWidth() - 64.0f - 150.0f, 44.0f);
    g.setFont (theme::label());
    g.setColour (theme::accent);
    g.drawText (juce::String::fromUTF8 ("ÉDITION DU SON  ·  ") + t->name.toUpperCase(), head.removeFromTop (16.0f), juce::Justification::centredLeft);
    g.setFont (theme::title (22.0f));
    g.setColour (theme::text);
    const auto name = t->sample.isEmpty() ? juce::String::fromUTF8 ("Piste vide") : juce::File (t->sample).getFileName();
    g.drawFittedText (name, head.toNearestInt(), juce::Justification::centredLeft, 1);

    const auto w = waveArea();
    g.setColour (theme::panel);
    g.fillRoundedRectangle (w.expanded (0.0f, 6.0f), theme::smallRadius);

    const auto data = peaksOf;
    if (data == nullptr || data->forward.getNumSamples() == 0)
    {
        g.setFont (theme::body (14.0f));
        g.setColour (theme::textDim);
        g.drawText (t->sample.isEmpty() ? juce::String::fromUTF8 ("Glissez un son sur la piste, ou choisissez-en un sur la Carte.")
                                        : juce::String::fromUTF8 ("Chargement du son…"),
                    w, juce::Justification::centred);
    }
    else
    {
        const auto n = data->forward.getNumSamples();
        const auto lengthMs = 1000.0 * n / data->rate;

        // Ligne du zéro, forme d'onde, parties coupées assombries.
        g.setColour (theme::text.withAlpha (0.08f));
        g.fillRect (w.getX(), w.getCentreY() - 0.5f, w.getWidth(), 1.0f);
        {
            juce::Graphics::ScopedSaveState s (g);
            g.reduceClipRegion (w.toNearestInt());
            drawWave (g, w, viewStart, viewEnd, colour.withAlpha (0.85f));

            if (ed.loop)
            {
                const auto lx = xOf (ed.loopStart), rx = xOf (ed.loopEnd);
                g.setColour (theme::selection.withAlpha (0.16f));
                g.fillRect (juce::Rectangle<float> (lx, w.getY(), rx - lx, w.getHeight()));
            }

            g.setColour (theme::background.withAlpha (0.7f));
            g.fillRect (w.withRight (xOf (ed.start)));
            g.fillRect (w.withLeft (xOf (ed.end)));

            // Fondus : courbes sur la forme d'onde.
            const auto msToFrac = [&] (float ms) { return (float) (ms / lengthMs); };
            g.setColour (theme::text.withAlpha (0.55f));
            if (ed.fadeIn > 0.0f)
            {
                juce::Path f;
                f.startNewSubPath (xOf (ed.start), w.getBottom());
                f.quadraticTo (xOf (ed.start), w.getY(), xOf (juce::jmin (ed.end, ed.start + msToFrac (ed.fadeIn))), w.getY());
                g.strokePath (f, juce::PathStrokeType (1.5f));
            }
            if (ed.fadeOut > 0.0f && ! ed.loop)
            {
                juce::Path f;
                f.startNewSubPath (xOf (juce::jmax (ed.start, ed.end - msToFrac (ed.fadeOut))), w.getY());
                f.quadraticTo (xOf (ed.end), w.getY(), xOf (ed.end), w.getBottom());
                g.strokePath (f, juce::PathStrokeType (1.5f));
            }
        }

        // Marqueurs : début (drapeau en haut), fin (drapeau en bas), boucle (bleu acier).
        const auto drawMarker = [&] (float frac, juce::Colour col, bool flagTop, const juce::String& label, bool hot)
        {
            const auto x = xOf (frac);
            if (x < w.getX() - 1.0f || x > w.getRight() + 1.0f)
                return;
            g.setColour (col.withAlpha (hot ? 1.0f : 0.85f));
            g.fillRect (x - (hot ? 1.0f : 0.75f), w.getY() - 6.0f, hot ? 2.0f : 1.5f, w.getHeight() + 12.0f);
            const auto fy = flagTop ? w.getY() - 6.0f : w.getBottom() - 12.0f;
            juce::Rectangle<float> flag (x, fy, 22.0f, 18.0f);
            if (frac > 0.9f) flag.setX (x - 22.0f);
            g.fillRoundedRectangle (flag, 3.0f);
            g.setColour (theme::onAccent);
            g.setFont (theme::bold (10.5f));
            g.drawText (label, flag, juce::Justification::centred);
        };
        if (ed.loop)
        {
            drawMarker (ed.loopStart, theme::selection, false, "B", hover == Marker::loopStart || dragging == Marker::loopStart);
            drawMarker (ed.loopEnd, theme::selection, false, "B", hover == Marker::loopEnd || dragging == Marker::loopEnd);
        }
        drawMarker (ed.start, theme::accent, true, "D", hover == Marker::start || dragging == Marker::start);
        drawMarker (ed.end, theme::accent, true, "F", hover == Marker::end || dragging == Marker::end);

        // Règle en millisecondes.
        {
            const auto visibleMs = (viewEnd - viewStart) * lengthMs;
            double tick = 1.0;
            for (auto candidate : { 1.0, 2.0, 5.0, 10.0, 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
            {
                tick = candidate;
                if (w.getWidth() * candidate / visibleMs >= 80.0)
                    break;
            }
            g.setFont (theme::mono (10.5f));
            const auto y = w.getBottom() + 8.0f;
            for (auto ms = std::ceil (viewStart * lengthMs / tick) * tick; ms <= viewEnd * lengthMs; ms += tick)
            {
                const auto x = xOf ((float) (ms / lengthMs));
                g.setColour (theme::textFaint);
                g.fillRect (x, y, 1.0f, 5.0f);
                g.setColour (theme::textDim);
                g.drawText (formatMs (ms), juce::Rectangle<float> (x + 3.0f, y - 1.0f, 70.0f, 14.0f), juce::Justification::centredLeft);
            }
        }

        // Barre d'ensemble : tout le son, la partie visible encadrée.
        {
            const auto o = overviewArea();
            g.setColour (theme::panel);
            g.fillRoundedRectangle (o, 6.0f);
            drawWave (g, o.reduced (0.0f, 3.0f), 0.0, 1.0, colour.withAlpha (0.5f));
            const auto vx = o.getX() + (float) viewStart * o.getWidth(), vw = juce::jmax (6.0f, (float) (viewEnd - viewStart) * o.getWidth());
            g.setColour (theme::text.withAlpha (viewEnd - viewStart < 0.999 ? 0.14f : 0.05f));
            g.fillRoundedRectangle (juce::Rectangle<float> (vx, o.getY(), vw, o.getHeight()), 6.0f);
            g.setColour (theme::accent.withAlpha (0.7f));
            g.drawRoundedRectangle (juce::Rectangle<float> (vx, o.getY(), vw, o.getHeight()).reduced (0.5f), 6.0f, 1.0f);
            g.setColour (theme::accent);
            g.fillRect (o.getX() + ed.start * o.getWidth() - 0.5f, o.getY(), 1.0f, o.getHeight());
            g.fillRect (o.getX() + ed.end * o.getWidth() - 0.5f, o.getY(), 1.0f, o.getHeight());
        }

        // Infos : durée jouée, fréquence, mode.
        {
            auto info = juce::Rectangle<float> (w.getX(), w.getY() - 22.0f, w.getWidth(), 16.0f);
            g.setFont (theme::mono (11.5f));
            g.setColour (theme::textDim);
            const auto played = (ed.end - ed.start) * lengthMs;
            g.drawText (formatMs (played) + "  /  " + formatMs (lengthMs) + "   ·   " + juce::String (data->rate / 1000.0, 1) + " kHz"
                            + (t->reverse ? juce::String::fromUTF8 ("   ·   à l'envers") : juce::String()),
                        info, juce::Justification::centredRight);
        }

    }

    // Libellés des glissières.
    const auto sliderLabel = [&] (juce::Slider& s, const juce::String& text, const juce::String& value)
    {
        auto r = s.getBounds().toFloat().translated (0.0f, -22.0f).withHeight (16.0f);
        g.setFont (theme::label());
        g.setColour (theme::textDim);
        g.drawText (text, r, juce::Justification::centredLeft);
        g.setFont (theme::mono (11.5f));
        g.setColour (theme::text);
        g.drawText (value, r, juce::Justification::centredRight);
    };
    sliderLabel (fadeIn, juce::String::fromUTF8 ("FONDU D'ENTRÉE"), formatMs (ed.fadeIn));
    sliderLabel (fadeOut, "FONDU DE SORTIE", ed.loop ? juce::String::fromUTF8 ("—") : formatMs (ed.fadeOut));
    sliderLabel (volume, "VOLUME", (ed.gain > 0.0f ? "+" : "") + juce::String (ed.gain, 1) + " dB");

    // Enveloppe de hauteur.
    {
        const auto& pe = t->pitchEnv;
        g.setFont (theme::label());
        g.setColour (pe.isOn() ? theme::accent : theme::textDim);
        g.drawText ("ENVELOPPE DE HAUTEUR", envArea.toFloat().removeFromTop (16.0f), juce::Justification::centredLeft);
        sliderLabel (envAmount, juce::String::fromUTF8 ("QUANTITÉ"), (pe.amount > 0.0f ? "+" : "") + juce::String (juce::roundToInt (pe.amount)) + " demi-tons");
        sliderLabel (envAttack, "ATTAQUE", formatMs (pe.attack));
        sliderLabel (envDecay, "DECAY", formatMs (pe.decay));
        sliderLabel (envSustain, "SUSTAIN", juce::String (juce::roundToInt (pe.sustain * 100.0f)) + " %");
        sliderLabel (envRelease, "RELEASE", formatMs (pe.release));
    }

    // Accordeur en arc.
    {
        const auto a = tunerArea();
        g.setColour (theme::panel);
        g.fillRoundedRectangle (a, theme::smallRadius);
        g.setFont (theme::label());
        g.setColour (theme::textDim);
        g.drawText ("ACCORDEUR", a.reduced (16.0f, 10.0f).removeFromTop (14.0f), juce::Justification::centredLeft);

        const auto centre = juce::Point<float> (a.getCentreX(), a.getY() + 112.0f);
        const auto radius = 78.0f, sweep = juce::MathConstants<float>::pi * 0.62f;
        juce::Path arc;
        arc.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, -sweep, sweep, true);
        g.setColour (theme::text.withAlpha (0.14f));
        g.strokePath (arc, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        for (int cents = -50; cents <= 50; cents += 10)
        {
            const auto angle = sweep * (float) cents / 50.0f;
            const auto len = cents == 0 ? 12.0f : (cents % 50 == 0 ? 8.0f : 5.0f);
            const auto p1 = centre.getPointOnCircumference (radius - 7.0f, angle);
            const auto p2 = centre.getPointOnCircumference (radius - 7.0f - len, angle);
            g.setColour (cents == 0 ? theme::green : theme::textFaint);
            g.drawLine ({ p1, p2 }, cents == 0 ? 2.0f : 1.0f);
        }

        const auto freq = pitchHz > 0.0 ? pitchHz * std::pow (2.0, ((double) t->pitch + (double) t->detune * 0.01) / 12.0) : 0.0;
        if (freq > 0.0)
        {
            int note = 0;
            const auto cents = dko::sampletools::centsFromNearest (freq, kit.get().tuning, note);
            const auto dotColour = std::abs (cents) < 5.0 ? theme::green : (std::abs (cents) < 20.0 ? theme::accent : theme::red);
            const auto pos = centre.getPointOnCircumference (radius, sweep * (float) juce::jlimit (-50.0, 50.0, cents) / 50.0f);
            g.setColour (dotColour.withAlpha (0.3f));
            g.fillEllipse (juce::Rectangle<float> (22.0f, 22.0f).withCentre (pos));
            g.setColour (dotColour);
            g.fillEllipse (juce::Rectangle<float> (13.0f, 13.0f).withCentre (pos));

            const auto noteName = dko::sampletools::noteName (note);
            g.setFont (theme::title (30.0f));
            g.setColour (theme::text);
            g.drawText (noteName.upToFirstOccurrenceOf ("  ", false, false), juce::Rectangle<float> (a.getX(), centre.y - 44.0f, a.getWidth(), 36.0f), juce::Justification::centred);
            g.setFont (theme::body (12.0f));
            g.setColour (theme::textDim);
            g.drawText (noteName.fromFirstOccurrenceOf ("  ", false, false).trim(), juce::Rectangle<float> (a.getX(), centre.y - 8.0f, a.getWidth(), 16.0f), juce::Justification::centred);
            g.setFont (theme::mono (12.0f));
            g.setColour (theme::text);
            g.drawText (juce::String (freq, 1) + " Hz   " + (cents >= 0.0 ? "+" : "") + juce::String (juce::roundToInt (cents)) + " cents",
                        juce::Rectangle<float> (a.getX(), centre.y + 16.0f, a.getWidth(), 18.0f), juce::Justification::centred);
        }
        else
        {
            g.setFont (theme::body (13.0f));
            g.setColour (theme::textDim);
            g.drawFittedText (juce::String::fromUTF8 ("Pas de note nette\n(bruit, clap, charley…)"),
                              juce::Rectangle<float> (a.getX(), centre.y - 40.0f, a.getWidth(), 50.0f).toNearestInt(), juce::Justification::centred, 2);
        }

        sliderLabel (transpose, "TRANSPOSITION", (t->pitch > 0.0f ? "+" : "") + juce::String (t->pitch, std::abs (t->pitch - std::round (t->pitch)) > 0.01f ? 1 : 0) + " demi-tons");
        sliderLabel (detune, "DETUNE", (t->detune > 0.0f ? "+" : "") + juce::String (juce::roundToInt (t->detune)) + " cents");

        const auto ref = referenceBox();
        g.setColour (theme::raised.withAlpha (hover == Marker::reference || dragging == Marker::reference ? 1.0f : 0.7f));
        g.fillRoundedRectangle (ref, 8.0f);
        g.setFont (theme::mono (12.0f));
        g.setColour (theme::text);
        g.drawText ("La = " + juce::String (kit.get().tuning, 1) + " Hz", ref, juce::Justification::centred);
    }
}

//==============================================================================
void SampleEditor::mouseMove (const juce::MouseEvent& e)
{
    const auto m = markerAt (e.position);
    if (m != hover)
    {
        hover = m;
        repaint();
    }
    setMouseCursor (m == Marker::reference ? juce::MouseCursor::UpDownResizeCursor
                  : m == Marker::none || m == Marker::overview ? juce::MouseCursor::NormalCursor
                                                               : juce::MouseCursor::LeftRightResizeCursor);
}

void SampleEditor::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    if (! card().contains (e.getPosition()))
    {
        if (onClose) onClose();
        return;
    }

    dragging = markerAt (e.position);
    if (dragging == Marker::none && waveArea().contains (e.position))
    {
        // Clic dans la forme d'onde hors d'un marqueur : on écoute.
        engine.trigger (index, 1.0f);
        return;
    }
    if (dragging == Marker::overview)
    {
        const auto o = overviewArea();
        const auto span = viewEnd - viewStart;
        const auto f = (double) (e.position.x - o.getX()) / o.getWidth();
        if (f < viewStart || f > viewEnd)
        {
            viewStart = juce::jlimit (0.0, 1.0 - span, f - span * 0.5);
            viewEnd = viewStart + span;
        }
        dragViewStart = viewStart;
        repaint();
        return;
    }
    if (dragging == Marker::reference)
    {
        dragReference = kit.get().tuning;
        kit.beginGesture();
        return;
    }
    if (dragging != Marker::none)
        kit.beginGesture();
}

void SampleEditor::mouseDrag (const juce::MouseEvent& e)
{
    switch (dragging)
    {
        case Marker::overview:
        {
            const auto o = overviewArea();
            const auto span = viewEnd - viewStart;
            viewStart = juce::jlimit (0.0, 1.0 - span, dragViewStart + (double) e.getDistanceFromDragStartX() / o.getWidth());
            viewEnd = viewStart + span;
            repaint();
            return;
        }
        case Marker::reference:
        {
            const auto hz = juce::jlimit (400.0f, 480.0f, std::round ((dragReference - (float) e.getDistanceFromDragStartY() * 0.1f) * 10.0f) / 10.0f);
            kit.editQuiet ([hz] (dko::Kit& k) { k.tuning = hz; });
            return;
        }
        case Marker::start: case Marker::end: case Marker::loopStart: case Marker::loopEnd:
        {
            const auto f = snapped (fractionAt (e.position.x));
            const auto which = dragging;
            editTrack ([f, which] (dko::Track::Edit& ed, dko::Track&)
            {
                constexpr float gap = 0.001f;
                switch (which)
                {
                    case Marker::start:
                        ed.start = juce::jlimit (0.0f, ed.end - gap, f);
                        ed.loopStart = juce::jmax (ed.loopStart, ed.start);
                        ed.loopEnd = juce::jmax (ed.loopEnd, ed.loopStart + gap);
                        break;
                    case Marker::end:
                        ed.end = juce::jlimit (ed.start + gap, 1.0f, f);
                        ed.loopEnd = juce::jmin (ed.loopEnd, ed.end);
                        ed.loopStart = juce::jmin (ed.loopStart, ed.loopEnd - gap);
                        break;
                    case Marker::loopStart: ed.loopStart = juce::jlimit (ed.start, ed.loopEnd - gap, f); break;
                    case Marker::loopEnd:   ed.loopEnd = juce::jlimit (ed.loopStart + gap, ed.end, f); break;
                    case Marker::none: case Marker::overview: case Marker::reference: break;
                }
            }, true);
            return;
        }
        case Marker::none:
            return;
    }
}

void SampleEditor::mouseUp (const juce::MouseEvent&)
{
    dragging = Marker::none;
    repaint();
}

void SampleEditor::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (! waveArea().contains (e.position) && ! overviewArea().contains (e.position))
        return;

    // Molette : zoom autour du curseur (au plus 0,2 % du son visible).
    const auto anchor = waveArea().contains (e.position) ? (double) fractionAt (e.position.x) : (viewStart + viewEnd) * 0.5;
    const auto factor = std::pow (0.8, (double) (std::abs (wheel.deltaY) > 0.0f ? wheel.deltaY : wheel.deltaX) * 4.0);
    const auto span = juce::jlimit (0.002, 1.0, (viewEnd - viewStart) * factor);
    const auto ratio = (anchor - viewStart) / (viewEnd - viewStart);
    viewStart = juce::jlimit (0.0, 1.0 - span, anchor - ratio * span);
    viewEnd = viewStart + span;
    repaint();
}

void SampleEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (referenceBox().contains (e.position))
    {
        kit.edit ([] (dko::Kit& k) { k.tuning = 440.0f; });
        return;
    }
    if (waveArea().contains (e.position) || overviewArea().contains (e.position))
    {
        viewStart = 0.0;
        viewEnd = 1.0;
        repaint();
    }
}

bool SampleEditor::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        if (onClose) onClose();
        return true;
    }
    if (key == juce::KeyPress::spaceKey)
    {
        engine.trigger (index, 1.0f);
        return true;
    }
    return false;
}
