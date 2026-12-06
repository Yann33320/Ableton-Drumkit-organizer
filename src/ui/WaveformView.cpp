#include "WaveformView.h"

namespace
{
    constexpr double sweepSeconds = 0.55;
    constexpr double pulseSeconds = 3.0;
    constexpr float margin = 6.0f;

    // Enveloppe min/max d'un clip entre deux instants (secondes), lue dans l'audio lui-même
    // pour rester précise même sur un son très court.
    juce::Range<float> envelope (const AudioClip& c, double t0, double t1)
    {
        const auto n = c.audio.getNumSamples();
        const auto channels = c.audio.getNumChannels();
        const auto i0 = juce::jlimit (0, n, (int) std::floor (t0 * c.rate));
        const auto i1 = juce::jlimit (i0, n, juce::jmax ((int) std::ceil (t1 * c.rate), i0 + 1));

        float a = 0.0f, b = 0.0f;
        for (int i = i0; i < i1; ++i)
        {
            float v = 0.0f;
            for (int ch = 0; ch < channels; ++ch)
                v += c.audio.getSample (ch, i);
            v /= (float) juce::jmax (1, channels);
            a = juce::jmin (a, v);
            b = juce::jmax (b, v);
        }
        return { a, b };
    }

    float peakOf (const AudioClip& c)
    {
        float p = 0.0f;
        for (auto v : c.peaks)
            p = juce::jmax (p, std::abs (v));
        return p;
    }
}

WaveformView::WaveformView()
{
    setRepaintsOnMouseActivity (false);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void WaveformView::setClip (std::shared_ptr<const AudioClip> c, double s, double sp)
{
    const auto changed = c != clip;
    clip = std::move (c);
    start = s;
    span = juce::jmax (0.01, sp);
    rebuild();

    if (changed && clip != nullptr)
        startAnimation();

    repaint();
}

void WaveformView::setReference (std::shared_ptr<const AudioClip> r, double rs)
{
    reference = std::move (r);
    referenceStart = rs;
    rebuild();
    repaint();
}

void WaveformView::setPlayback (PreviewPlayer* p, int id)
{
    player = p;
    playerId = id;
}

void WaveformView::setHighlighted (bool h)
{
    if (h != highlighted)
    {
        highlighted = h;
        repaint();
    }
}

void WaveformView::setReduceAnimations (bool r)
{
    reduceAnimations = r;
    if (r)
    {
        sweep = 1.0f;
        pulse = 0.0f;
    }
}

void WaveformView::resized()
{
    rebuild();
}

void WaveformView::startAnimation()
{
    if (reduceAnimations)
    {
        sweep = 1.0f;
        return;
    }

    animationStart = juce::Time::getMillisecondCounterHiRes() / 1000.0;
    sweep = 0.0f;
    startTimerHz (60);
}

double WaveformView::xToSeconds (float x) const
{
    const auto w = juce::jmax (1.0f, (float) getWidth() - 2.0f * margin);
    return start + (double) ((x - margin) / w) * span;
}

float WaveformView::secondsToX (double s) const
{
    const auto w = (float) getWidth() - 2.0f * margin;
    return margin + (float) ((s - start) / span) * w;
}

void WaveformView::rebuild()
{
    lo.clear();
    hi.clear();
    diffZones.clear();

    const auto columns = juce::jmax (0, (int) ((float) getWidth() - 2.0f * margin));
    if (clip == nullptr || ! clip->ok || columns == 0)
        return;

    lo.resize ((size_t) columns);
    hi.resize ((size_t) columns);
    const auto perColumn = span / columns;

    for (int x = 0; x < columns; ++x)
    {
        const auto e = envelope (*clip, start + x * perColumn, start + (x + 1) * perColumn);
        lo[(size_t) x] = e.getStart();
        hi[(size_t) x] = e.getEnd();
    }

    // Zones qui diffèrent de la référence : formes comparées à volume égal, écart > 4 dB.
    if (reference != nullptr && reference != clip && reference->ok)
    {
        const auto pa = juce::jmax (1.0e-6f, peakOf (*clip));
        const auto pb = juce::jmax (1.0e-6f, peakOf (*reference));
        int runStart = -1;

        for (int x = 0; x <= columns; ++x)
        {
            bool differs = false;

            if (x < columns)
            {
                const auto a = juce::jmax (-lo[(size_t) x], hi[(size_t) x]) / pa;
                const auto rb = envelope (*reference, referenceStart + x * perColumn, referenceStart + (x + 1) * perColumn);
                const auto b = juce::jmax (-rb.getStart(), rb.getEnd()) / pb;
                const auto loud = juce::jmax (a, b) > 0.01f;
                differs = loud && std::abs (juce::Decibels::gainToDecibels (a, -60.0f) - juce::Decibels::gainToDecibels (b, -60.0f)) > 4.0f;
            }

            if (differs && runStart < 0)
                runStart = x;
            else if (! differs && runStart >= 0)
            {
                if (x - runStart >= 3)
                    diffZones.push_back ({ margin + (float) runStart, margin + (float) x });
                runStart = -1;
            }
        }
    }
}

void WaveformView::timerCallback()
{
    const auto now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
    const auto elapsed = now - animationStart;
    bool animating = false;

    if (sweep < 1.0f)
    {
        const auto t = juce::jlimit (0.0, 1.0, elapsed / sweepSeconds);
        sweep = (float) (1.0 - std::pow (1.0 - t, 3.0));   // départ rapide, arrivée douce
        animating = sweep < 1.0f;
    }

    if (! diffZones.empty() && ! reduceAnimations && elapsed < pulseSeconds)
    {
        pulse = (float) (0.5 + 0.5 * std::sin (elapsed * juce::MathConstants<double>::twoPi * 1.2));
        animating = true;
    }
    else
    {
        pulse = 0.0f;
    }

    const auto playing = player != nullptr && player->isPlaying() && player->getPlayingId() == playerId;
    if (playing || wasPlaying)
        animating = true;
    wasPlaying = playing;

    repaint();

    if (! animating)
        stopTimer();
}

void WaveformView::mouseDown (const juce::MouseEvent& e)
{
    if (onClick != nullptr && clip != nullptr)
        onClick (juce::jlimit (0.0, clip->duration, xToSeconds ((float) e.x)));
}

void WaveformView::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto inner = bounds.reduced (margin, 4.0f);
    const auto cy = inner.getCentreY();
    const auto half = inner.getHeight() * 0.5f;

    g.setColour (theme::background);
    g.fillRoundedRectangle (bounds, theme::smallRadius);
    g.setColour (isMouseOver() ? theme::border.brighter (0.3f) : theme::border);
    g.drawRoundedRectangle (bounds.reduced (0.5f), theme::smallRadius, 1.0f);

    // Grille d'oscilloscope.
    g.setColour (theme::text.withAlpha (0.045f));
    for (int i = 1; i < 8; ++i)
        g.drawVerticalLine ((int) (inner.getX() + inner.getWidth() * (float) i / 8.0f), inner.getY(), inner.getBottom());
    g.drawHorizontalLine ((int) (cy - half * 0.5f), inner.getX(), inner.getRight());
    g.drawHorizontalLine ((int) (cy + half * 0.5f), inner.getX(), inner.getRight());
    g.setColour (theme::text.withAlpha (0.1f));
    g.drawHorizontalLine ((int) cy, inner.getX(), inner.getRight());

    if (clip == nullptr)
    {
        g.setColour (theme::textDim);
        g.setFont (theme::mono (11.0f));
        g.drawText (juce::String::fromUTF8 ("chargement…"), bounds, juce::Justification::centred);
        return;
    }

    if (! clip->ok || lo.empty())
    {
        g.setColour (theme::red.withAlpha (0.8f));
        g.setFont (theme::mono (11.0f));
        g.drawText ("fichier illisible", bounds, juce::Justification::centred);
        return;
    }

    // Zones différentes, en ambre (pulsent pendant quelques secondes, puis restent visibles).
    for (auto& z : diffZones)
    {
        g.setColour (theme::amber.withAlpha (0.07f + 0.12f * pulse));
        g.fillRect (juce::Rectangle<float> (z.getStart(), inner.getY(), z.getLength(), inner.getHeight()));
        g.setColour (theme::amber.withAlpha (0.35f));
        g.fillRect (juce::Rectangle<float> (z.getStart(), inner.getBottom() - 2.0f, z.getLength(), 2.0f));
    }

    // Enveloppe en chemins : contour haut, contour bas, et surface entre les deux.
    juce::Path top, bottom, area;
    const auto columns = (int) lo.size();
    const auto toY = [&] (float v) { return cy - juce::jlimit (-1.0f, 1.0f, v) * half; };

    for (int x = 0; x < columns; ++x)
    {
        const auto px = margin + (float) x + 0.5f;
        if (x == 0) { top.startNewSubPath (px, toY (hi[0])); bottom.startNewSubPath (px, toY (lo[0])); }
        else        { top.lineTo (px, toY (hi[(size_t) x])); bottom.lineTo (px, toY (lo[(size_t) x])); }
    }

    area = top;
    for (int x = columns; --x >= 0;)
        area.lineTo (margin + (float) x + 0.5f, toY (lo[(size_t) x]));
    area.closeSubPath();

    const auto playing = player != nullptr && player->isPlaying() && player->getPlayingId() == playerId;
    const auto playX = playing ? secondsToX (player->getPositionSeconds()) : -1.0f;

    const auto drawWave = [&] (juce::Colour line, float fillAlpha, bool glow)
    {
        g.setColour (line.withAlpha (fillAlpha));
        g.fillPath (area);

        if (glow)
        {
            for (auto [width, alpha] : { std::pair { 6.0f, 0.06f }, { 3.5f, 0.12f } })
            {
                g.setColour (line.withAlpha (alpha));
                g.strokePath (top, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.strokePath (bottom, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
        }

        g.setColour (line);
        g.strokePath (top, juce::PathStrokeType (1.2f));
        g.strokePath (bottom, juce::PathStrokeType (1.2f));
    };

    juce::Graphics::ScopedSaveState reveal (g);
    const auto revealX = margin + (float) columns * sweep;
    g.reduceClipRegion (juce::Rectangle<float> (0.0f, 0.0f, revealX, bounds.getHeight()).toNearestInt());

    if (playing)
    {
        // Partie déjà jouée : allumée. Reste : éteinte.
        {
            juce::Graphics::ScopedSaveState s (g);
            g.reduceClipRegion (juce::Rectangle<float> (0.0f, 0.0f, playX, bounds.getHeight()).toNearestInt());
            drawWave (theme::accent, 0.22f, true);
        }
        {
            juce::Graphics::ScopedSaveState s (g);
            g.excludeClipRegion (juce::Rectangle<float> (0.0f, 0.0f, playX, bounds.getHeight()).toNearestInt());
            drawWave (theme::textDim.withAlpha (0.55f), 0.12f, false);
        }

        // Traînée lumineuse derrière la tête de lecture.
        const juce::Rectangle<float> trail (playX - 70.0f, inner.getY(), 70.0f, inner.getHeight());
        g.setGradientFill (juce::ColourGradient (theme::accent.withAlpha (0.0f), trail.getX(), 0.0f,
                                                 theme::accent.withAlpha (0.16f), trail.getRight(), 0.0f, false));
        g.fillRect (trail);
        g.setColour (theme::accent.withAlpha (0.25f));
        g.fillRect (juce::Rectangle<float> (playX - 2.0f, inner.getY(), 5.0f, inner.getHeight()));
        g.setColour (theme::accent);
        g.fillRect (juce::Rectangle<float> (playX - 0.5f, inner.getY(), 1.5f, inner.getHeight()));
    }
    else
    {
        drawWave (highlighted ? theme::accent.withAlpha (0.75f) : theme::textDim.withAlpha (0.8f),
                  highlighted ? 0.14f : 0.16f, highlighted);
    }

    // Faisceau du balayage d'ouverture.
    if (sweep < 1.0f)
    {
        const juce::Rectangle<float> beam (revealX - 24.0f, inner.getY(), 24.0f, inner.getHeight());
        g.setGradientFill (juce::ColourGradient (theme::accent.withAlpha (0.0f), beam.getX(), 0.0f,
                                                 theme::accent.withAlpha (0.35f), beam.getRight(), 0.0f, false));
        g.fillRect (beam);
        g.setColour (theme::accent);
        g.fillRect (juce::Rectangle<float> (revealX - 1.0f, inner.getY(), 1.5f, inner.getHeight()));
    }
}
