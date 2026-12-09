#include "TrackColumn.h"

using namespace layout;

namespace
{
    constexpr int padSize = 38;
    constexpr int addHeight = 46;

    juce::String noteName (int note)
    {
        return juce::MidiMessage::getMidiNoteName (note, true, true, 3);
    }

    // Le son de la piste avec ses réglages d'« Édition du son » appliqués (début, fin, sens,
    // fondus, volume, stéréo, phase) : Ableton le charge tel quel dans un Simpler.
    juce::AudioBuffer<float> renderEdited (const SampleData& data, const dko::Track& t)
    {
        const auto& src = t.reverse ? data.reversed : data.forward;
        const auto total = data.forward.getNumSamples();
        const auto& ed = t.edit;
        auto from = (int) (ed.start * (float) total), to = (int) (ed.end * (float) total);
        if (t.reverse) { const auto a = total - to, b = total - from; from = a; to = b; }
        from = juce::jlimit (0, total, from);
        to = juce::jlimit (from, total, to);
        const auto n = juce::jmax (1, to - from);
        const auto channels = juce::jmax (1, src.getNumChannels());

        juce::AudioBuffer<float> out (channels, n);
        out.clear();
        for (int c = 0; c < channels; ++c)
            out.copyFrom (c, 0, src, juce::jmin (c, src.getNumChannels() - 1), from, juce::jmin (n, src.getNumSamples() - from));

        if (channels == 2 && ed.stereo == 1)
        {
            juce::AudioBuffer<float> swapped (2, n);
            swapped.copyFrom (0, 0, out, 1, 0, n);
            swapped.copyFrom (1, 0, out, 0, 0, n);
            out = swapped;
        }
        else if (channels == 2 && ed.stereo == 2)
        {
            out.addFrom (0, 0, out, 1, 0, n);
            out.applyGain (0, 0, n, 0.5f);
            out.copyFrom (1, 0, out, 0, 0, n);
        }

        out.applyGain (juce::Decibels::decibelsToGain (ed.gain) * (ed.invert ? -1.0f : 1.0f));
        const auto fadeIn = juce::jmin (n, (int) (ed.fadeIn * 0.001 * data.rate));
        const auto fadeOut = juce::jmin (n, (int) (ed.fadeOut * 0.001 * data.rate));
        if (fadeIn > 0)  out.applyGainRamp (0, fadeIn, 0.0f, 1.0f);
        if (fadeOut > 0) out.applyGainRamp (n - fadeOut, fadeOut, 1.0f, 0.0f);
        return out;
    }
}

TrackColumn::TrackColumn (KitModel& k, SequencerEngine& e, AppState& s) : kit (k), engine (e), state (s)
{
    kit.addChangeListener (this);
    state.addChangeListener (this);
    startTimerHz (30);
}

TrackColumn::~TrackColumn()
{
    kit.removeChangeListener (this);
    state.removeChangeListener (this);
}

void TrackColumn::setMode (Mode m)
{
    mode = m;
    repaint();
}

void TrackColumn::setArrowColour (juce::Colour c)
{
    if (c != arrowColour)
    {
        arrowColour = c;
        repaint();
    }
}

void TrackColumn::changeListenerCallback (juce::ChangeBroadcaster*)
{
    setScroll (scroll);   // le nombre de pistes a pu changer
    repaint();
}

void TrackColumn::timerCallback()
{
    // Témoins d'activité : la pastille s'allume quand la piste joue.
    bool any = false;
    for (int i = 0; i < (int) kit.get().tracks.size(); ++i)
        any = any || engine.getActivity (i) > 0.02f;

    static bool wasActive = false;
    if (any || wasActive)
        repaint (listArea());
    wasActive = any;
}

//==============================================================================
juce::Rectangle<int> TrackColumn::listArea() const
{
    return { 0, rowTop, columnWidth + stripWidth, juce::jmax (0, getHeight() - rowTop - miniMapHeight) };
}

juce::Rectangle<int> TrackColumn::rowBounds (int track) const
{
    return { 0, rowTop + track * rowHeight - scroll, columnWidth, rowHeight };
}

juce::Rectangle<int> TrackColumn::addButtonBounds() const
{
    const auto y = rowTop + (int) kit.get().tracks.size() * rowHeight - scroll + 12;
    return { 22, y, columnWidth - 44, addHeight - 8 };
}

juce::Rectangle<int> TrackColumn::padBounds (int track) const
{
    const auto r = rowBounds (track);
    return { 22, r.getCentreY() - padSize / 2, padSize, padSize };
}

juce::Rectangle<int> TrackColumn::muteBounds (int track) const
{
    const auto r = rowBounds (track);
    return { columnWidth - 18 - 22 - 6 - 22, r.getCentreY() - 11, 22, 22 };
}

juce::Rectangle<int> TrackColumn::soloBounds (int track) const
{
    const auto r = rowBounds (track);
    return { columnWidth - 18 - 22, r.getCentreY() - 11, 22, 22 };
}

juce::Rectangle<int> TrackColumn::swapBounds (int track) const
{
    return muteBounds (track).translated (-28, 0);
}

juce::Rectangle<int> TrackColumn::mutateBounds (int track) const
{
    return swapBounds (track).translated (-28, 0);
}

void TrackColumn::setHotSwapTrack (int t)
{
    hotSwapTrack = t;
    repaint();
}

juce::Rectangle<int> TrackColumn::stripBounds (int track) const
{
    const auto r = rowBounds (track);
    return { columnWidth + 6, r.getCentreY() - 15, stripWidth - 12, 30 };
}

int TrackColumn::trackAt (juce::Point<int> p) const
{
    if (! listArea().contains (p))
        return -1;
    const auto i = (p.y - rowTop + scroll) / rowHeight;
    return juce::isPositiveAndBelow (i, (int) kit.get().tracks.size()) && p.y - rowTop + scroll >= 0 ? i : -1;
}

int TrackColumn::maxScroll() const
{
    const auto content = (int) kit.get().tracks.size() * rowHeight + addHeight + 16;
    return juce::jmax (0, content - listArea().getHeight());
}

void TrackColumn::setScroll (int s)
{
    s = juce::jlimit (0, maxScroll(), s);
    if (s == scroll)
        return;
    scroll = s;
    if (renameEditor != nullptr)
        renameEditor.reset();
    repaint();
    if (onScrolled)
        onScrolled();
}

void TrackColumn::scrollToTrack (int track)
{
    const auto r = rowBounds (track);
    const auto list = listArea();
    if (r.getY() < list.getY())
        setScroll (scroll - (list.getY() - r.getY()));
    else if (r.getBottom() + addHeight > list.getBottom())
        setScroll (scroll + (r.getBottom() + addHeight - list.getBottom()));
}

void TrackColumn::resized()
{
    setScroll (scroll);
}

//==============================================================================
void TrackColumn::paint (juce::Graphics& g)
{
    const auto& k = kit.get();
    const auto& tracks = k.tracks;

    // Fond de la colonne et ligne de séparation (la bande de droite reste sur le fond).
    g.setColour (theme::background);
    g.fillRect (getLocalBounds());
    theme::drawLine (g, juce::Rectangle<float> ((float) columnWidth - 1.0f, 0.0f, 1.0f, (float) getHeight()), true);

    g.setFont (theme::label());
    g.setColour (theme::textFaint);
    g.drawText ("PISTES", juce::Rectangle<int> (28, rowTop - 34, 120, 18), juce::Justification::centredLeft);
    g.setFont (theme::mono (11.0f));
    g.drawText (juce::String ((int) tracks.size()), juce::Rectangle<int> (columnWidth - 70, rowTop - 34, 46, 18), juce::Justification::centredRight);

    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (listArea());

        for (int i = 0; i < (int) tracks.size(); ++i)
        {
            const auto r = rowBounds (i);
            if (r.getBottom() < rowTop || r.getY() > listArea().getBottom())
                continue;

            const auto& t = tracks[(size_t) i];
            const auto colour = theme::categoryColour (t.category);
            const auto selected = i == kit.getSelectedTrack();
            const auto dragged = reordering && i == downTrack;

            if (selected || i == hoverTrack)
            {
                g.setColour (selected ? theme::raised : theme::raised.withAlpha (0.45f));
                g.fillRect (r);
                if (selected)
                {
                    g.setColour (theme::accent);
                    g.fillRoundedRectangle (juce::Rectangle<float> (0.0f, (float) r.getY() + 12.0f, 3.0f, (float) r.getHeight() - 24.0f), 1.5f);
                }
            }

            g.setOpacity (dragged ? 0.4f : 1.0f);

            // Pastille : anneau de la couleur du son, initiales ; s'allume quand la piste joue.
            const auto pad = padBounds (i).toFloat();
            const auto act = engine.getActivity (i);
            if (act > 0.02f)
            {
                g.setColour (colour.withAlpha (0.35f * act));
                g.fillEllipse (pad.expanded (6.0f * act));
                g.setColour (colour.withAlpha (0.25f + 0.5f * act));
                g.fillEllipse (pad.reduced (1.0f));
            }
            g.setColour (t.sample.isEmpty() ? colour.withAlpha (0.45f) : colour);
            g.drawEllipse (pad.reduced (1.0f), 2.0f);
            g.setFont (theme::bold (11.5f));
            g.setColour (t.sample.isEmpty() ? colour.withAlpha (0.6f) : colour.brighter (0.2f));
            g.drawText (dko::Kit::initials (t.name), pad, juce::Justification::centred);
            if (! t.layers.empty())
            {
                // Sons empilés : petite pastille « +n » en bas à droite.
                const auto badge = juce::Rectangle<float> (pad.getRight() - 12.0f, pad.getBottom() - 11.0f, 16.0f, 13.0f);
                g.setColour (theme::background);
                g.fillRoundedRectangle (badge.expanded (1.5f), 6.0f);
                g.setColour (colour);
                g.fillRoundedRectangle (badge, 6.0f);
                g.setColour (theme::background);
                g.setFont (theme::bold (9.5f));
                g.drawText ("+" + juce::String ((int) t.layers.size()), badge, juce::Justification::centred);
            }

            // Nom et son, centrés sur la pastille.
            auto text = juce::Rectangle<int> (72, r.getCentreY() - 19, mutateBounds (i).getX() - 78, 38);
            g.setFont (theme::bold (13.5f));
            g.setColour (theme::text);
            g.drawText (t.name, text.removeFromTop (19), juce::Justification::centredLeft, true);
            g.setFont (theme::body (11.5f));
            g.setColour (theme::textDim);
            g.drawText (t.sample.isEmpty() ? juce::String::fromUTF8 ("Aucun son") : widgets::sampleName (t.sample),
                        text, juce::Justification::centredLeft, true);

            // M et S.
            const auto drawToggle = [&] (juce::Rectangle<int> b, const char* letter, bool on, juce::Colour onColour)
            {
                g.setColour (on ? onColour : theme::raised.brighter (0.06f));
                g.fillRoundedRectangle (b.toFloat(), 5.0f);
                g.setColour (on ? theme::background : theme::textDim);
                g.setFont (theme::bold (11.0f));
                g.drawText (letter, b, juce::Justification::centred);
            };
            {
                // Échange à chaud : deux flèches qui tournent ; allumé = ambre.
                const auto sw = swapBounds (i).toFloat();
                const auto on = hotSwapTrack == i;
                g.setColour (on ? theme::accent : theme::raised.brighter (0.06f));
                g.fillRoundedRectangle (sw, 5.0f);
                theme::drawIcon (g, 23, sw.reduced (4.0f), on ? theme::onAccent : theme::textDim, 1.5f);

                // Muter : brin d'ADN.
                const auto mb = mutateBounds (i).toFloat();
                g.setColour (theme::raised.brighter (0.06f));
                g.fillRoundedRectangle (mb, 5.0f);
                theme::drawIcon (g, 25, mb.reduced (4.0f), t.sample.isEmpty() ? theme::textFaint : theme::textDim, 1.4f);
            }
            drawToggle (muteBounds (i), "M", t.mute, theme::textDim.brighter (0.4f));
            drawToggle (soloBounds (i), "S", t.solo, theme::amber);

            g.setOpacity (1.0f);

            // Bande de droite : flèche (Carte) ou poignée MIDI (Séquenceur).
            const auto sb = stripBounds (i).toFloat();
            if (mode == Mode::map && ! arrowColour.isTransparent())
            {
                const auto over = hoverStrip == i;
                g.setColour (arrowColour.withAlpha (over ? 0.3f : 0.12f));
                g.fillRoundedRectangle (sb, 8.0f);
                g.setColour (arrowColour.withAlpha (over ? 1.0f : 0.7f));
                g.drawRoundedRectangle (sb.reduced (0.5f), 8.0f, 1.2f);
                theme::drawIcon (g, 24, sb.withSizeKeepingCentre (16.0f, 16.0f), arrowColour.brighter (0.3f), 1.8f);
            }
            else if (mode == Mode::sequencer)
            {
                const auto over = hoverStrip == i;
                if (over)
                {
                    g.setColour (theme::raised);
                    g.fillRoundedRectangle (sb, 8.0f);
                }
                theme::drawIcon (g, 16, sb.withSizeKeepingCentre (15.0f, 15.0f), over ? colour : theme::textFaint, 1.6f);
            }
        }

        // Repère de dépôt pendant un glisser-déposer.
        if (reordering && dropIndex >= 0)
        {
            const auto y = (float) (rowTop + dropIndex * rowHeight - scroll);
            g.setColour (theme::accent);
            g.fillRoundedRectangle (juce::Rectangle<float> (14.0f, y - 1.5f, (float) columnWidth - 28.0f, 3.0f), 1.5f);
        }

        // « + Ajouter une piste ».
        const auto add = addButtonBounds().toFloat();
        g.setColour (hoverAdd ? theme::raised : juce::Colours::transparentBlack);
        g.fillRoundedRectangle (add, theme::radius);
        g.setColour (theme::text.withAlpha (hoverAdd ? 0.25f : 0.12f));
        juce::Path outline;
        outline.addRoundedRectangle (add.reduced (0.5f), theme::radius);
        const float dashes[] = { 4.0f, 4.0f };
        juce::Path dashed;
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, outline, dashes, 2);
        g.fillPath (dashed);
        g.setColour (hoverAdd ? theme::text : theme::textDim);
        g.setFont (theme::body (13.0f));
        g.drawText (juce::String::fromUTF8 ("+  Ajouter une piste"), add, juce::Justification::centred);
    }

    // Petite ombre quand la liste défile.
    if (scroll > 0)
    {
        g.setGradientFill (juce::ColourGradient (theme::background, 0.0f, (float) rowTop, theme::background.withAlpha (0.0f), 0.0f, (float) rowTop + 14.0f, false));
        g.fillRect (0, rowTop, columnWidth - 1, 14);
    }

    paintMiniMap (g, getLocalBounds().removeFromBottom (miniMapHeight).withWidth (columnWidth));
}

void TrackColumn::paintMiniMap (juce::Graphics& g, juce::Rectangle<int> area)
{
    theme::drawLine (g, area.toFloat().withHeight (1.0f).withWidth ((float) columnWidth - 1.0f));

    auto in = area.reduced (22, 18);
    const auto circle = in.removeFromLeft (in.getHeight()).toFloat();
    g.setColour (theme::background.darker (0.25f));
    g.fillEllipse (circle);
    g.setColour (theme::text.withAlpha (0.07f));
    g.drawEllipse (circle.reduced (0.5f), 1.0f);

    // Positions sur la carte des sons des pistes.
    const auto map = state.getMap();
    const auto results = state.getResults();
    if (map != mapSeen)
    {
        mapSeen = map;
        soundIndex.clear();
        if (map != nullptr && map->source != nullptr)
            for (int i = 0; i < (int) map->source->sounds.size(); ++i)
                soundIndex[map->source->sounds[(size_t) i].path] = i;
    }
    if (map == nullptr && results != nullptr && ! results->sounds.empty())
        state.requestMap();

    const auto& tracks = kit.get().tracks;
    int shown = 0;
    if (map != nullptr)
    {
        juce::Graphics::ScopedSaveState save (g);
        juce::Path clip;
        clip.addEllipse (circle.reduced (3.0f));
        g.reduceClipRegion (clip);

        const auto square = circle.reduced (circle.getWidth() * 0.12f);
        for (int i = 0; i < (int) tracks.size(); ++i)
        {
            const auto it = soundIndex.find (tracks[(size_t) i].sample);
            if (it == soundIndex.end() || ! map->points[(size_t) it->second].placed)
                continue;
            const auto& p = map->points[(size_t) it->second];
            const juce::Point<float> c { square.getX() + p.x * square.getWidth(), square.getY() + p.y * square.getHeight() };
            const auto colour = theme::categoryColour (tracks[(size_t) i].category);
            const auto selected = i == kit.getSelectedTrack();
            g.setColour (colour.withAlpha (0.3f));
            g.fillEllipse (juce::Rectangle<float> (selected ? 14.0f : 10.0f, selected ? 14.0f : 10.0f).withCentre (c));
            g.setColour (colour);
            g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (c));
            if (selected)
            {
                g.setColour (theme::text);
                g.drawEllipse (juce::Rectangle<float> (9.0f, 9.0f).withCentre (c), 1.0f);
            }
            ++shown;
        }
    }

    in.removeFromLeft (16);
    auto text = in.withSizeKeepingCentre (in.getWidth(), 62);
    g.setFont (theme::label());
    g.setColour (theme::textDim);
    g.drawText ("KIT SUR LA CARTE", text.removeFromTop (18), juce::Justification::centredLeft);
    g.setFont (theme::body (11.5f));
    g.setColour (theme::textFaint);
    const auto sub = map == nullptr ? juce::String::fromUTF8 ("La carte apparaît après le scan de vos dossiers.")
                   : shown == 0 ? juce::String::fromUTF8 ("Mettez des sons sur les pistes : ils s'affichent ici.")
                                : juce::String::fromUTF8 ("Un point par piste, à sa place dans le nuage.");
    g.drawFittedText (sub, text, juce::Justification::topLeft, 3, 1.0f);
}

//==============================================================================
void TrackColumn::mouseMove (const juce::MouseEvent& e)
{
    const auto p = e.getPosition();
    const auto t = p.x < columnWidth ? trackAt (p) : -1;
    const auto s = p.x >= columnWidth ? trackAt ({ 10, p.y }) : -1;
    const auto add = addButtonBounds().contains (p) && listArea().contains (p);
    const auto overSwap = t >= 0 && swapBounds (t).contains (p);
    const auto overMutate = t >= 0 && mutateBounds (t).contains (p);

    if (t != hoverTrack || s != hoverStrip || add != hoverAdd || overSwap != hoverSwap || overMutate != hoverMutate)
    {
        hoverMutate = overMutate;
        hoverSwap = overSwap;
        hoverTrack = t;
        hoverStrip = s;
        hoverAdd = add;

        juce::String tip;
        if (s >= 0 && mode == Mode::sequencer)
            tip = juce::String::fromUTF8 ("Glisser vers Ableton : la piste devient un clip MIDI · avec Alt (Option sur Mac) : le son arrive dans un Simpler");
        else if (s >= 0 && ! arrowColour.isTransparent())
            tip = juce::String::fromUTF8 ("Mettre le son choisi sur cette piste · Maj + clic : l'empiler sur le son de la piste");
        else if (overMutate)
            tip = juce::String::fromUTF8 ("Muter : le plugin crée des variantes de ce son (graine et mutations)");
        else if (overSwap)
            tip = juce::String::fromUTF8 ("Échange à chaud : chaque son cliqué sur la Carte remplace celui de la piste (Ctrl/Cmd+Z pour revenir)");
        else if (t >= 0)
            tip = juce::String::fromUTF8 ("Clic : choisir · pastille : écouter (clic droit : sons empilés) · double-clic : renommer · glisser : déplacer · clic droit : menu");
        setTooltip (tip);
        setMouseCursor (add || (s >= 0 && (mode == Mode::sequencer || ! arrowColour.isTransparent()))
                        ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void TrackColumn::mouseExit (const juce::MouseEvent&)
{
    hoverTrack = hoverStrip = -1;
    hoverAdd = false;
    repaint();
}

void TrackColumn::mouseDown (const juce::MouseEvent& e)
{
    const auto p = e.getPosition();
    downTrack = -1;
    reordering = downOnStrip = midiDragged = false;

    if (! listArea().contains (p))
        return;

    if (addButtonBounds().contains (p))
    {
        addTrack();
        return;
    }

    if (p.x >= columnWidth)
    {
        const auto t = trackAt ({ 10, p.y });
        if (t < 0)
            return;
        downTrack = t;
        downOnStrip = true;
        if (mode == Mode::map && ! arrowColour.isTransparent())
        {
            if (e.mods.isShiftDown() && onLayer) onLayer (t);
            else if (onAssign)                  onAssign (t);
        }
        return;
    }

    const auto t = trackAt (p);
    if (t < 0)
        return;

    if (e.mods.isPopupMenu())
    {
        kit.selectTrack (t);
        // 3.3.1 : clic droit sur la pastille (le rond qui s'allume) : les sons empilés de la piste.
        if (padBounds (t).expanded (4).contains (p) && onLayers)
            onLayers (t);
        else
            showTrackMenu (t);
        return;
    }

    if (mutateBounds (t).contains (p))
    {
        kit.selectTrack (t);
        if (onMutate && kit.get().tracks[(size_t) t].sample.isNotEmpty())
            onMutate (t, false);
        return;
    }
    if (swapBounds (t).contains (p))
    {
        kit.selectTrack (t);
        setHotSwapTrack (hotSwapTrack == t ? -1 : t);
        if (onHotSwap)
            onHotSwap (hotSwapTrack);
        return;
    }
    if (muteBounds (t).contains (p))
    {
        kit.edit ([t] (dko::Kit& k) { k.tracks[(size_t) t].mute = ! k.tracks[(size_t) t].mute; });
        return;
    }
    if (soloBounds (t).contains (p))
    {
        kit.edit ([t] (dko::Kit& k) { k.tracks[(size_t) t].solo = ! k.tracks[(size_t) t].solo; });
        return;
    }

    kit.selectTrack (t);
    downTrack = t;

    if (padBounds (t).expanded (4).contains (p))
        engine.trigger (t, 1.0f);
}

void TrackColumn::mouseDrag (const juce::MouseEvent& e)
{
    if (downTrack < 0)
        return;

    if (downOnStrip)
    {
        if (mode == Mode::sequencer && ! midiDragged && e.getDistanceFromDragStart() > 4)
        {
            midiDragged = true;
            dragMidi (downTrack);
        }
        return;
    }

    if (! reordering && std::abs (e.getDistanceFromDragStartY()) > 5)
        reordering = true;

    if (reordering)
    {
        const auto y = e.getPosition().y;
        dropIndex = juce::jlimit (0, (int) kit.get().tracks.size(), (y - rowTop + scroll + rowHeight / 2) / rowHeight);

        // Défilement automatique près des bords.
        if (y < rowTop + 10)                       setScroll (scroll - 8);
        else if (y > listArea().getBottom() - 10)  setScroll (scroll + 8);
        repaint();
    }
}

void TrackColumn::mouseUp (const juce::MouseEvent&)
{
    if (reordering && dropIndex >= 0 && downTrack >= 0)
    {
        const auto from = downTrack;
        const auto to = dropIndex > from ? dropIndex - 1 : dropIndex;
        if (to != from)
        {
            kit.edit ([from, to] (dko::Kit& k) { k.moveTrack (from, to); });
            kit.selectTrack (to);
        }
    }

    reordering = false;
    dropIndex = -1;
    downTrack = -1;
    repaint();
}

void TrackColumn::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto p = e.getPosition();
    const auto t = p.x < columnWidth ? trackAt (p) : -1;
    if (t >= 0 && ! muteBounds (t).contains (p) && ! soloBounds (t).contains (p) && ! swapBounds (t).contains (p) && ! mutateBounds (t).contains (p) && ! padBounds (t).contains (p))
        startRename (t);
}

void TrackColumn::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    setScroll (scroll - juce::roundToInt (w.deltaY * 220.0f));
}

//==============================================================================
void TrackColumn::addTrack()
{
    if ((int) kit.get().tracks.size() >= dko::Kit::maxTracks)
        return;

    kit.edit ([] (dko::Kit& k) { k.addTrack(); });
    const auto last = (int) kit.get().tracks.size() - 1;
    kit.selectTrack (last);
    setScroll (maxScroll());
    startRename (last);
}

void TrackColumn::startRename (int track)
{
    if (! juce::isPositiveAndBelow (track, (int) kit.get().tracks.size()))
        return;

    scrollToTrack (track);
    renaming = track;
    renameEditor = std::make_unique<juce::TextEditor>();
    auto& ed = *renameEditor;
    ed.setFont (theme::bold (13.5f));
    ed.setText (kit.get().tracks[(size_t) track].name, false);
    ed.selectAll();
    const auto r = rowBounds (track);
    ed.setBounds (68, r.getCentreY() - 20, mutateBounds (track).getX() - 74, 24);
    ed.setIndents (4, 3);

    auto commit = [this, self = juce::Component::SafePointer<TrackColumn> (this)]
    {
        if (renameEditor == nullptr)
            return;
        const auto name = renameEditor->getText().trim();
        const auto t = renaming;
        juce::MessageManager::callAsync ([safe = self] { if (safe) safe->renameEditor.reset(); });
        if (name.isNotEmpty() && juce::isPositiveAndBelow (t, (int) kit.get().tracks.size()) && name != kit.get().tracks[(size_t) t].name)
            kit.edit ([t, name] (dko::Kit& k) { k.tracks[(size_t) t].name = name; });
        renaming = -1;
    };

    ed.onReturnKey = commit;
    ed.onFocusLost = commit;
    ed.onEscapeKey = [this, self = juce::Component::SafePointer<TrackColumn> (this)] { renaming = -1; juce::MessageManager::callAsync ([safe = self] { if (safe) safe->renameEditor.reset(); }); };
    addAndMakeVisible (ed);
    ed.grabKeyboardFocus();
}

void TrackColumn::showTrackMenu (int track)
{
    const auto& t = kit.get().tracks[(size_t) track];
    juce::PopupMenu menu, outputs, notes, choke;

    outputs.addItem (100, "Sortie principale", true, t.output == 0);
    for (int i = 1; i <= dko::Kit::numOutputs; ++i)
        outputs.addItem (100 + i, juce::String::fromUTF8 ("Sortie séparée « Piste ") + juce::String (i) + juce::String::fromUTF8 (" »"), true, t.output == i);

    for (int n = 24; n <= 96; ++n)
        notes.addItem (200 + n, noteName (n) + "  (" + juce::String (n) + ")", true, t.note == n);

    choke.addItem (300, "Aucun", true, t.choke == 0);
    for (int c = 1; c <= 4; ++c)
        choke.addItem (300 + c, "Groupe " + juce::String (c), true, t.choke == c);

    menu.addSectionHeader (t.name);
    menu.addItem (7, juce::String::fromUTF8 ("Réglages de la piste…"));
    menu.addItem (10, juce::String::fromUTF8 ("Sons empilés (couches)…"));
    menu.addItem (8, juce::String::fromUTF8 ("Muter…"), t.sample.isNotEmpty());
    menu.addItem (9, juce::String::fromUTF8 ("Muter le kit…"));
    menu.addItem (1, "Renommer");
    menu.addItem (2, "Dupliquer");
    menu.addItem (3, juce::String::fromUTF8 ("Écouter"), t.sample.isNotEmpty());
    menu.addItem (4, "Retirer le son", t.sample.isNotEmpty());
    menu.addItem (5, "Effacer les cases du pattern");
    menu.addSeparator();
    menu.addSubMenu ("Sortie vers Ableton", outputs);
    menu.addSubMenu ("Note MIDI", notes);
    menu.addSubMenu ("Groupe de coupure", choke);
    menu.addSeparator();
    menu.addItem (6, "Supprimer la piste", kit.get().tracks.size() > 1);

    juce::Component::SafePointer<TrackColumn> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe, track] (int id)
    {
        if (safe == nullptr || id == 0 || ! juce::isPositiveAndBelow (track, (int) safe->kit.get().tracks.size()))
            return;

        auto& kit = safe->kit;
        if (id == 7)      { if (safe->onTrackSettings) safe->onTrackSettings (track); }
        else if (id == 8) { if (safe->onMutate) safe->onMutate (track, false); }
        else if (id == 9) { if (safe->onMutate) safe->onMutate (track, true); }
        else if (id == 10) { if (safe->onLayers) safe->onLayers (track); }
        else if (id == 1) safe->startRename (track);
        else if (id == 2)
        {
            kit.edit ([track] (dko::Kit& k)
            {
                auto copy = k.tracks[(size_t) track];
                copy.id = k.nextId++;
                copy.name = copy.name + " (copie)";
                copy.solo = false;
                k.tracks.insert (k.tracks.begin() + track + 1, copy);
            });
            kit.selectTrack (track + 1);
        }
        else if (id == 3) safe->engine.trigger (track, 1.0f);
        else if (id == 4) kit.edit ([track] (dko::Kit& k) { k.tracks[(size_t) track].sample = {}; });
        else if (id == 5) kit.edit ([track] (dko::Kit& k)
                          {
                              auto& steps = k.tracks[(size_t) track].steps;
                              if (juce::isPositiveAndBelow (k.editPattern, (int) steps.size()))
                                  std::fill (steps[(size_t) k.editPattern].begin(), steps[(size_t) k.editPattern].end(), 0.0f);
                          });
        else if (id == 6) kit.edit ([track] (dko::Kit& k) { k.removeTrack (track); });
        else if (id >= 300) kit.edit ([track, id] (dko::Kit& k) { k.tracks[(size_t) track].choke = id - 300; });
        else if (id >= 200) kit.edit ([track, id] (dko::Kit& k) { k.tracks[(size_t) track].note = id - 200; });
        else if (id >= 100) kit.edit ([track, id] (dko::Kit& k) { k.tracks[(size_t) track].output = id - 100; });
    });
}

void TrackColumn::dragMidi (int track)
{
    const auto& k = kit.get();
    if (! juce::isPositiveAndBelow (track, (int) k.tracks.size()))
        return;

    // Alt (Option sur Mac) : on glisse le son lui-même, réglages compris. Déposé sur une piste MIDI
    // d'Ableton (ou dans une zone vide), il arrive dans un Simpler prêt à jouer.
    if (juce::ModifierKeys::currentModifiers.isAltDown())
    {
        const auto& t = k.tracks[(size_t) track];
        const auto data = kit.sampleOf (t.sample);
        if (data == nullptr || data->forward.getNumSamples() == 0)
            return;
        const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Twinless Sons");
        folder.createDirectory();
        const auto file = folder.getChildFile (juce::File::createLegalFileName (t.name + " - " + juce::File (t.sample).getFileNameWithoutExtension()) + ".wav");
        file.deleteFile();
        const auto audio = t.edit.isDefault() && ! t.reverse ? data->forward : renderEdited (*data, t);
        {
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
            auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}
                                                          .withSampleRate (data->rate)
                                                          .withNumChannels (audio.getNumChannels())
                                                          .withBitsPerSample (24));
            if (writer == nullptr || ! writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples()))
                return;
        }
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this);
        return;
    }

    // Un fichier .mid par piste, nommé comme la piste : Ableton en fait un clip MIDI.
    const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Twinless MIDI");
    folder.createDirectory();
    const auto name = juce::File::createLegalFileName (k.name + " - " + k.tracks[(size_t) track].name);
    const auto file = folder.getChildFile (name + ".mid");
    const auto data = k.toMidiFile (track);

    if (file.replaceWithData (data.getData(), data.getSize()))
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this);
}
