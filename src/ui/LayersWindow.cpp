#include "LayersWindow.h"

namespace
{
    constexpr int cardWidth = 820, rowH = 92;

    juce::String panText (double v)
    {
        return std::abs (v) < 0.01 ? juce::String ("C") : (v < 0 ? "G " : "D ") + juce::String (juce::roundToInt (std::abs (v) * 100.0));
    }
}

LayersWindow::LayersWindow (KitModel& k, SequencerEngine& e, int track) : kit (k), engine (e), index (track)
{
    setWantsKeyboardFocus (true);

    for (int l = 0; l < dko::Track::maxLayers; ++l)
    {
        auto* row = rows.add (new LayerRow());
        const auto setup = [this, l] (juce::Slider& s, double min, double max, double def, std::function<void (dko::Track::Layer&, float)> set)
        {
            s.setSliderStyle (juce::Slider::LinearHorizontal);
            s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
            s.setRange (min, max, 0.0);
            s.setDoubleClickReturnValue (true, def);
            s.onDragStart = [this] { kit.beginGesture(); };
            s.onValueChange = [this, &s, l, set]
            {
                if (syncing) return;
                const auto v = (float) s.getValue();
                const auto i = index;
                kit.editQuiet ([i, l, v, set] (dko::Kit& kk)
                {
                    if (juce::isPositiveAndBelow (i, (int) kk.tracks.size()) && juce::isPositiveAndBelow (l, (int) kk.tracks[(size_t) i].layers.size()))
                        set (kk.tracks[(size_t) i].layers[(size_t) l], v);
                });
                repaint();
            };
            addChildComponent (s);
        };
        setup (row->level, 0.0, 1.0, 60.0 / 66.0, [] (dko::Track::Layer& ly, float v) { ly.level = v; });
        setup (row->pan, -1.0, 1.0, 0.0, [] (dko::Track::Layer& ly, float v) { ly.pan = v; });
        setup (row->pitch, -24.0, 24.0, 0.0, [] (dko::Track::Layer& ly, float v) { ly.pitch = std::round (v); });
        setup (row->start, 0.0, 0.5, 0.0, [] (dko::Track::Layer& ly, float v) { ly.start = v; });

        for (auto* b : { &row->mute, &row->remove })
        {
            theme::makeChip (*b);
            addChildComponent (b);
        }
        row->mute.onClick = [this, l]
        {
            const auto i = index;
            kit.edit ([i, l] (dko::Kit& kk) { auto& ls = kk.tracks[(size_t) i].layers; if (juce::isPositiveAndBelow (l, (int) ls.size())) ls[(size_t) l].mute = ! ls[(size_t) l].mute; });
        };
        row->remove.onClick = [this, l]
        {
            const auto i = index;
            kit.edit ([i, l] (dko::Kit& kk) { auto& ls = kk.tracks[(size_t) i].layers; if (juce::isPositiveAndBelow (l, (int) ls.size())) ls.erase (ls.begin() + l); });
        };
    }

    theme::makePrimary (addFromMap);
    addFromMap.setTooltip (juce::String::fromUTF8 ("Empile le son choisi sur la Carte (ou écouté dans sa liste) sur cette piste"));
    addFromMap.onClick = [this]
    {
        if (getMapSound)
        {
            const auto [path, category] = getMapSound();
            if (path.isNotEmpty())
                addLayer (path, category);
        }
    };
    theme::makeChip (addFromFile);
    addFromFile.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 ("Son à empiler"), juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
        juce::Component::SafePointer<LayersWindow> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& fc)
        {
            if (safe != nullptr && fc.getResult().existsAsFile())
                safe->addLayer (fc.getResult().getFullPathName(), 11);
        });
    };
    theme::makeChip (listen);
    listen.onClick = [this] { engine.trigger (index, 1.0f); };
    for (auto* b : { &addFromMap, &addFromFile, &listen })
        addAndMakeVisible (b);

    closeButton.setTooltip (juce::String::fromUTF8 ("Fermer (Échap)"));
    closeButton.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible (closeButton);

    kit.addChangeListener (this);
    sync();
}

LayersWindow::~LayersWindow()
{
    kit.removeChangeListener (this);
}

void LayersWindow::addLayer (const juce::String& path, int category)
{
    const auto i = index;
    kit.edit ([i, path, category] (dko::Kit& kk)
    {
        if (! juce::isPositiveAndBelow (i, (int) kk.tracks.size()))
            return;
        auto& t = kk.tracks[(size_t) i];
        if (t.sample.isEmpty())
        {
            // Piste vide : le son devient le son principal.
            t.sample = path;
            t.category = category;
            return;
        }
        if ((int) t.layers.size() >= dko::Track::maxLayers)
            return;
        dko::Track::Layer l;
        l.sample = path;
        l.category = category;
        t.layers.push_back (l);
    });
    engine.trigger (index, 1.0f);
}

void LayersWindow::changeListenerCallback (juce::ChangeBroadcaster*)
{
    if (! juce::isPositiveAndBelow (index, (int) kit.get().tracks.size()))
    {
        if (onClose) onClose();
        return;
    }
    sync();
}

void LayersWindow::sync()
{
    const auto& k = kit.get();
    if (! juce::isPositiveAndBelow (index, (int) k.tracks.size()))
        return;
    const auto& t = k.tracks[(size_t) index];
    const juce::ScopedValueSetter<bool> svs (syncing, true);

    for (int l = 0; l < rows.size(); ++l)
    {
        auto& row = *rows[l];
        const auto used = l < (int) t.layers.size();
        for (auto* c : std::initializer_list<juce::Component*> { &row.level, &row.pan, &row.pitch, &row.start, &row.mute, &row.remove })
            c->setVisible (used);
        if (! used)
            continue;
        const auto& ly = t.layers[(size_t) l];
        const auto colour = theme::categoryColour (ly.category);
        for (auto* s : { &row.level, &row.pan, &row.pitch, &row.start })
            widgets::setColour (*s, colour);
        if (! row.level.isMouseButtonDown()) row.level.setValue (ly.level, juce::dontSendNotification);
        if (! row.pan.isMouseButtonDown())   row.pan.setValue (ly.pan, juce::dontSendNotification);
        if (! row.pitch.isMouseButtonDown()) row.pitch.setValue (ly.pitch, juce::dontSendNotification);
        if (! row.start.isMouseButtonDown()) row.start.setValue (ly.start, juce::dontSendNotification);
        row.mute.setToggleState (ly.mute, juce::dontSendNotification);
    }

    const auto full = (int) t.layers.size() >= dko::Track::maxLayers;
    addFromMap.setEnabled (! full);
    addFromFile.setEnabled (! full);
    resized();
    repaint();
}

juce::Rectangle<int> LayersWindow::card() const
{
    const auto height = 150 + rowH * (1 + dko::Track::maxLayers) + 70;
    return getLocalBounds().withSizeKeepingCentre (juce::jmin (cardWidth, getWidth() - 40), juce::jmin (height, getHeight() - 40));
}

juce::Rectangle<int> LayersWindow::rowBounds (int layer) const
{
    const auto c = card();
    return { c.getX() + 32, c.getY() + 96 + layer * rowH, c.getWidth() - 64, rowH - 8 };
}

void LayersWindow::resized()
{
    const auto c = card();
    closeButton.setBounds (c.getRight() - 32 - 40, c.getY() + 24, 40, 40);

    for (int l = 0; l < rows.size(); ++l)
    {
        auto r = rowBounds (l + 1).withTrimmedTop (34);
        auto& row = *rows[l];
        row.remove.setBounds (r.removeFromRight (80).withSizeKeepingCentre (80, 28));
        r.removeFromRight (8);
        row.mute.setBounds (r.removeFromRight (64).withSizeKeepingCentre (64, 28));
        r.removeFromRight (16);
        const auto w = (r.getWidth() - 3 * 16) / 4;
        for (auto* s : { &row.level, &row.pan, &row.pitch, &row.start })
        {
            s->setBounds (r.removeFromLeft (w).withTrimmedTop (16).withHeight (22));
            r.removeFromLeft (16);
        }
    }

    auto bottom = juce::Rectangle<int> (c.getX() + 32, c.getBottom() - 64, c.getWidth() - 64, 36);
    addFromMap.setBounds (bottom.removeFromLeft (240));
    bottom.removeFromLeft (10);
    addFromFile.setBounds (bottom.removeFromLeft (200));
    listen.setBounds (bottom.removeFromRight (150));
}

void LayersWindow::paint (juce::Graphics& g)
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
    g.drawText (juce::String::fromUTF8 ("SONS EMPILÉS"), head.removeFromTop (16.0f), juce::Justification::centredLeft);
    g.setFont (theme::title (22.0f));
    g.setColour (theme::text);
    g.drawText (t.name, head, juce::Justification::centredLeft, true);

    const auto drawName = [&] (juce::Rectangle<int> r, const juce::String& path, int category, const juce::String& tag, bool dim)
    {
        auto line = r.removeFromTop (26).toFloat();
        theme::drawLed (g, { line.getX() + 6.0f, line.getCentreY() }, theme::categoryColour (category), ! dim, 8.0f);
        line.removeFromLeft (20.0f);
        g.setFont (theme::label());
        g.setColour (theme::textDim);
        g.drawText (tag, line.removeFromLeft (110.0f), juce::Justification::centredLeft);
        g.setFont (theme::bold (13.5f));
        g.setColour (dim ? theme::textDim : theme::text);
        g.drawText (path.isEmpty() ? juce::String::fromUTF8 ("Aucun son") : widgets::sampleName (path), line, juce::Justification::centredLeft, true);
    };

    // Son principal : ses réglages sont ceux de la piste.
    {
        auto r = rowBounds (0);
        drawName (r, t.sample, t.category, juce::String::fromUTF8 ("SON PRINCIPAL"), t.sample.isEmpty());
        g.setFont (theme::body (12.0f));
        g.setColour (theme::textFaint);
        g.drawText (juce::String::fromUTF8 ("Réglé par la piste (niveau, hauteur, enveloppe, filtre, « Édition du son »). Les couches passent aussi par l'enveloppe et le filtre de la piste."),
                    r.withTrimmedTop (30).withHeight (24), juce::Justification::centredLeft, true);
        theme::drawLine (g, r.toFloat().removeFromBottom (1.0f).translated (0.0f, 4.0f));
    }

    for (int l = 0; l < dko::Track::maxLayers; ++l)
    {
        auto r = rowBounds (l + 1);
        if (l >= (int) t.layers.size())
        {
            if (l == (int) t.layers.size())
            {
                g.setFont (theme::body (12.5f));
                g.setColour (theme::textFaint);
                g.drawText (juce::String::fromUTF8 ("Ajoutez un son à empiler avec les boutons du bas (3 couches au plus)."),
                            r.withHeight (26), juce::Justification::centredLeft, true);
            }
            continue;
        }
        const auto& ly = t.layers[(size_t) l];
        drawName (r, ly.sample, ly.category, juce::String::fromUTF8 ("COUCHE ") + juce::String (l + 1), ly.mute);

        const auto& row = *rows[l];
        const std::pair<const juce::Slider*, juce::String> labels[] = {
            { &row.level, "VOLUME  " + juce::String (juce::Decibels::gainToDecibels (dko::Track::gainOf ((float) row.level.getValue()), -60.0f), 1) + " dB" },
            { &row.pan, "PAN  " + panText (row.pan.getValue()) },
            { &row.pitch, "HAUTEUR  " + juce::String (juce::roundToInt (row.pitch.getValue())) + " st" },
            { &row.start, juce::String::fromUTF8 ("DÉBUT  ") + juce::String (juce::roundToInt (row.start.getValue() * 100.0)) + " %" } };
        for (auto& [s, text] : labels)
        {
            g.setFont (theme::label());
            g.setColour (theme::textDim);
            g.drawText (text, s->getBounds().translated (0, -16).withHeight (14), juce::Justification::centredLeft, true);
        }
        if (l < (int) t.layers.size() - 1)
            theme::drawLine (g, r.toFloat().removeFromBottom (1.0f).translated (0.0f, 4.0f));
    }
}

void LayersWindow::mouseDown (const juce::MouseEvent& e)
{
    if (! card().contains (e.getPosition()) && onClose)
        onClose();
}

bool LayersWindow::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        if (onClose) onClose();
        return true;
    }
    return false;
}
