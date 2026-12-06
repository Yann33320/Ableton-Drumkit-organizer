#include "DuplicatesPage.h"

using namespace dko;

namespace
{
    constexpr int listWidth = 380;
    constexpr int rowHeight = 112;
    constexpr double preRoll = 0.01;

    juce::Colour typeColour (GroupType t)
    {
        switch (t)
        {
            case GroupType::exact:    return theme::red;
            case GroupType::near:     return theme::amber;
            case GroupType::sameName: return theme::violet;
        }
        return theme::textDim;
    }

    juce::String letterFor (int i)
    {
        return i < 26 ? juce::String::charToString ((juce::juce_wchar) ('A' + i)) : juce::String (i + 1);
    }

    juce::String folderLabel (const SoundInfo& s)
    {
        const auto parent = s.getFile().getParentDirectory();
        return parent.getParentDirectory().getFileName() + "/" + parent.getFileName();
    }
}

//==============================================================================
Comparator::Row::Row (Comparator& o, int i) : owner (o), index (i)
{
    letter.setButtonText (letterFor (i));
    letter.setTooltip (juce::String::fromUTF8 ("Écouter (espace : passer au son suivant)"));
    letter.onClick = [this] { owner.play (index, -1.0); };
    keepButton.setClickingTogglesState (false);
    keepButton.setTooltip (juce::String::fromUTF8 ("Choisir ce son comme exemplaire à garder"));
    keepButton.onClick = [this]
    {
        owner.chosenPath = owner.sound (index).path;
        owner.updateButtons();
    };
    wave.onClick = [this] (double s) { owner.play (index, s); };
    wave.setPlayback (&owner.state.getPlayer(), owner.generation * 1000 + index);

    addAndMakeVisible (letter);
    addAndMakeVisible (keepButton);
    addAndMakeVisible (wave);
}

void Comparator::Row::resized()
{
    auto r = getLocalBounds().reduced (0, 6);
    auto left = r.removeFromLeft (44);
    letter.setBounds (left.removeFromTop (44).reduced (2));
    r.removeFromLeft (10);
    auto info = r.removeFromBottom (36);
    keepButton.setBounds (info.removeFromRight (86).withSizeKeepingCentre (86, 26));
    wave.setBounds (r.withTrimmedBottom (4));
}

void Comparator::Row::paint (juce::Graphics& g)
{
    const auto& s = owner.sound (index);
    const auto kept = s.path == owner.chosenPath;
    auto info = getLocalBounds().reduced (0, 6).withTrimmedLeft (54).removeFromBottom (36).withTrimmedRight (96).toFloat();

    if (kept)
    {
        g.setColour (theme::lime.withAlpha (0.05f));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), theme::smallRadius);
        g.setColour (theme::lime.withAlpha (0.6f));
        g.fillRect (0.0f, 6.0f, 2.0f, (float) getHeight() - 12.0f);
    }

    // Ligne 1 : nom + dossier ; ligne 2 : caractéristiques en chiffres fixes.
    auto line1 = info.removeFromTop (18.0f);
    if (kept)
        line1.removeFromLeft (theme::drawLedLabel (g, line1.getX(), line1.getCentreY(), theme::lime, juce::String::fromUTF8 ("À GARDER")) + 6.0f);

    g.setFont (theme::bold (13.0f));
    g.setColour (theme::text);
    const auto name = s.getFile().getFileName();
    const auto nameWidth = juce::jmin (line1.getWidth() * 0.6f, juce::GlyphArrangement::getStringWidth (theme::bold (13.0f), name) + 2.0f);
    g.drawText (name, line1.removeFromLeft (nameWidth), juce::Justification::centredLeft, true);
    g.setFont (theme::body (11.5f));
    g.setColour (theme::textDim);
    g.drawText ("  " + folderLabel (s), line1, juce::Justification::centredLeft, true);

    std::vector<std::pair<juce::Range<int>, bool>> highlights;
    const auto spec = owner.specLine (index, highlights);
    const auto font = theme::mono (11.5f);
    auto x = info.getX();

    // Les valeurs qui diffèrent du son gardé sont surlignées en ambre.
    int pos = 0;
    for (auto& [range, differs] : highlights)
    {
        if (range.getStart() > pos)
        {
            const auto part = spec.substring (pos, range.getStart());
            g.setFont (font);
            g.setColour (theme::textDim);
            g.drawText (part, juce::Rectangle<float> (x, info.getY(), 400.0f, info.getHeight()), juce::Justification::centredLeft, false);
            x += juce::GlyphArrangement::getStringWidth (font, part);
        }

        const auto part = spec.substring (range.getStart(), range.getEnd());
        const auto w = juce::GlyphArrangement::getStringWidth (font, part);

        if (differs)
        {
            g.setColour (theme::amber.withAlpha (0.14f));
            g.fillRoundedRectangle (juce::Rectangle<float> (x - 2.0f, info.getCentreY() - 8.0f, w + 4.0f, 16.0f), 2.0f);
        }

        g.setFont (font);
        g.setColour (differs ? theme::amber : theme::text.withAlpha (0.85f));
        g.drawText (part, juce::Rectangle<float> (x, info.getY(), w + 2.0f, info.getHeight()), juce::Justification::centredLeft, false);
        x += w;
        pos = range.getEnd();
    }
}

//==============================================================================
Comparator::Comparator (AppState& s) : state (s)
{
    viewport.setViewedComponent (&rowHolder, false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);

    theme::makePrimary (keepButton);
    keepButton.onClick = [this]
    {
        if (group != nullptr)
        {
            state.keep (*group, chosenPath);
            if (onDecision) onDecision();
        }
    };
    keepAllButton.onClick = [this]
    {
        if (group != nullptr)
        {
            state.keepAll (*group);
            if (onDecision) onDecision();
        }
    };
    laterButton.onClick = [this] { if (onDecision) onDecision(); };
    resetButton.onClick = [this] { if (group != nullptr) state.resetDecision (*group); };
    resetButton.setTooltip (juce::String::fromUTF8 ("Remettre ce groupe « à vérifier »"));

    for (auto* b : { &keepButton, &keepAllButton, &laterButton, &resetButton })
        addAndMakeVisible (b);

    state.addChangeListener (this);
    setGroup (nullptr);
}

Comparator::~Comparator()
{
    state.removeChangeListener (this);
}

const SoundInfo& Comparator::sound (int index) const
{
    return results->sounds[(size_t) group->members[(size_t) index]];
}

void Comparator::setGroup (const DuplicateGroup* g)
{
    const auto sameGroup = g != nullptr && group != nullptr && g->key == group->key;
    results = state.getResults();

    if (sameGroup)
    {
        *group = *g;
        updateButtons();
        repaint();
        return;
    }

    stopPlayback();
    ++generation;
    rows.clear();
    clips.clear();
    group = g != nullptr ? std::make_unique<DuplicateGroup> (*g) : nullptr;

    if (group != nullptr)
    {
        chosenPath = state.keptPath (*group);
        clips.resize (group->members.size());

        for (int i = 0; i < (int) group->members.size(); ++i)
        {
            auto* row = rows.add (new Row (*this, i));
            row->wave.setReduceAnimations (state.getSettings().reduceAnimations);
            rowHolder.addAndMakeVisible (row);

            const auto gen = generation;
            state.loadClip (sound (i).path, [this, i, gen] (std::shared_ptr<const AudioClip> clip)
            {
                if (gen == generation)
                    clipLoaded (i, std::move (clip));
            });
        }
    }

    for (auto* b : { &keepButton, &keepAllButton, &laterButton, &resetButton })
        b->setVisible (group != nullptr);

    updateButtons();
    resized();
    repaint();
}

void Comparator::clipLoaded (int index, std::shared_ptr<const AudioClip> clip)
{
    clips[(size_t) index] = std::move (clip);
    layoutWaves();
}

void Comparator::layoutWaves()
{
    // Même échelle pour toutes les ondes : elles commencent toutes au début du son
    // (silence initial ignoré) et couvrent la durée du plus long.
    double span = 0.05;
    for (auto& c : clips)
        if (c != nullptr && c->ok)
            span = juce::jmax (span, c->duration - c->onset + preRoll);

    span = juce::jmin (span, 60.0);

    std::shared_ptr<const AudioClip> reference;
    if (group != nullptr && group->type != GroupType::exact)
        for (int i = 0; i < (int) clips.size(); ++i)
            if (sound (i).path == chosenPath)
                reference = clips[(size_t) i];

    for (int i = 0; i < rows.size(); ++i)
    {
        auto& c = clips[(size_t) i];
        if (c == nullptr)
            continue;

        auto& wave = rows[i]->wave;
        wave.setClip (c, c->onset - preRoll, span);
        wave.setReference (reference == c ? nullptr : reference, reference != nullptr ? reference->onset - preRoll : 0.0);
        wave.setHighlighted (sound (i).path == chosenPath);
    }
}

void Comparator::play (int index, double seconds)
{
    if (index < 0 || index >= (int) clips.size() || clips[(size_t) index] == nullptr)
        return;

    const auto& clip = clips[(size_t) index];
    state.play (clip, seconds < 0.0 ? clip->onset : seconds, generation * 1000 + index);

    for (auto* r : rows)
        r->wave.playbackChanged();
}

void Comparator::togglePlayback()
{
    auto& player = state.getPlayer();
    const auto playingIndex = player.isPlaying() ? player.getPlayingId() - generation * 1000 : -1;

    if (rows.isEmpty())
        return;

    if (playingIndex < 0 || playingIndex >= rows.size())
    {
        play (0, -1.0);
        return;
    }

    // Même instant dans le son suivant : on entend la différence sans recommencer.
    const auto next = (playingIndex + 1) % rows.size();
    const auto& from = clips[(size_t) playingIndex];
    const auto& to = clips[(size_t) next];

    if (from != nullptr && to != nullptr)
        play (next, juce::jmax (0.0, player.getPositionSeconds() - from->onset + to->onset));
}

void Comparator::stopPlayback()
{
    state.stop();
    for (auto* r : rows)
        r->wave.playbackChanged();
}

void Comparator::updateButtons()
{
    if (group == nullptr)
        return;

    int chosenIndex = 0;
    for (int i = 0; i < rows.size(); ++i)
    {
        const auto chosen = sound (i).path == chosenPath;
        if (chosen)
            chosenIndex = i;

        rows[i]->keepButton.setToggleState (chosen, juce::dontSendNotification);
        rows[i]->keepButton.setButtonText (chosen ? juce::String::fromUTF8 ("✓ Gardé") : juce::String ("Garder"));
        rows[i]->repaint();
    }

    const auto names = group->type == GroupType::sameName;
    keepButton.setButtonText ((names ? juce::String::fromUTF8 ("Garder seulement ") : juce::String ("Garder ")) + letterFor (chosenIndex));
    keepAllButton.setButtonText (names ? juce::String::fromUTF8 ("Garder tous (sons différents)")
                                       : juce::String::fromUTF8 ("Garder tous (sons en fait différents)"));
    keepAllButton.setVisible (group->type != GroupType::exact);
    resetButton.setVisible (state.statusOf (*group) != AppState::Status::toCheck);

    // Même nom : ce sont a priori des sons différents, donc « garder tous » est l'action principale.
    keepButton.getProperties().set ("primary", ! names);
    keepAllButton.getProperties().set ("primary", names);
    keepButton.repaint();
    keepAllButton.repaint();
    layoutWaves();
    resized();
    repaint();
}

juce::String Comparator::specLine (int index, std::vector<std::pair<juce::Range<int>, bool>>& highlights) const
{
    const auto& s = sound (index);
    const SoundInfo* keeper = nullptr;
    for (int i = 0; i < (int) group->members.size(); ++i)
        if (sound (i).path == chosenPath)
            keeper = &sound (i);
    if (keeper == nullptr)
        keeper = &sound (0);

    const auto bits = [] (const SoundInfo& x) { return x.bitDepth > 0 ? juce::String (x.bitDepth) + " bits" : juce::String::fromUTF8 ("—"); };
    const auto rate = [] (const SoundInfo& x) { return juce::String (x.sampleRate / 1000.0, 1) + " kHz"; };
    const auto ch   = [] (const SoundInfo& x) { return x.channels == 1 ? juce::String ("mono") : juce::String::fromUTF8 ("stéréo"); };
    const auto dur  = [] (const SoundInfo& x) { return theme::formatSeconds (x.duration); };
    const auto peak = [] (const SoundInfo& x) { return juce::String (x.peakDb, 1) + " dB"; };
    const auto size = [] (const SoundInfo& x) { return theme::formatBytes (x.fileSize); };

    juce::String line;
    const auto add = [&] (const juce::String& value, const juce::String& keeperValue)
    {
        if (line.isNotEmpty())
            line << "  ";
        const auto startPos = line.length();
        line << value;
        highlights.push_back ({ { startPos, line.length() }, value != keeperValue });
    };

    add (s.format, keeper->format);
    add (rate (s), rate (*keeper));
    add (bits (s), bits (*keeper));
    add (ch (s), ch (*keeper));
    add (dur (s), dur (*keeper));
    add (peak (s), peak (*keeper));
    add (size (s), size (*keeper));

    if (group->type == GroupType::near && s.path != keeper->path)
    {
        const auto score = Fingerprint::similarity (*keeper, s);
        add (juce::String (juce::roundToInt (score)) + " %", "100 %");
    }

    return line;
}

void Comparator::changeListenerCallback (juce::ChangeBroadcaster*)
{
    if (group != nullptr)
    {
        updateButtons();
        for (auto* r : rows)
            r->wave.setReduceAnimations (state.getSettings().reduceAnimations);
    }
}

void Comparator::resized()
{
    auto r = getLocalBounds().reduced (20, 16);
    r.removeFromTop (48);

    auto footer = r.removeFromBottom (44);
    footer.removeFromTop (8);
    keepButton.setBounds (footer.removeFromLeft (170));
    footer.removeFromLeft (8);
    if (keepAllButton.isVisible())
    {
        keepAllButton.setBounds (footer.removeFromLeft (250));
        footer.removeFromLeft (8);
    }
    laterButton.setBounds (footer.removeFromLeft (100));
    resetButton.setBounds (footer.removeFromRight (90));

    viewport.setBounds (r);
    const auto width = r.getWidth() - viewport.getScrollBarThickness() - 4;
    rowHolder.setSize (width, rows.size() * rowHeight);

    for (int i = 0; i < rows.size(); ++i)
        rows[i]->setBounds (0, i * rowHeight, width, rowHeight);
}

void Comparator::paint (juce::Graphics& g)
{
    g.setColour (theme::panel);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), theme::radius);

    auto header = getLocalBounds().reduced (20, 16).removeFromTop (40).toFloat();

    if (group == nullptr)
    {
        g.setColour (theme::textDim);
        g.setFont (theme::body());
        g.drawText (juce::String::fromUTF8 ("Sélectionnez un groupe à gauche pour comparer ses sons."),
                    getLocalBounds(), juce::Justification::centred);
        return;
    }

    const auto colour = typeColour (group->type);
    auto x = header.getX();
    x += theme::drawLedLabel (g, x, header.getY() + 8.0f, colour, DuplicateFinder::typeLabel (group->type));

    if (group->type == GroupType::near)
    {
        g.setFont (theme::mono (12.0f));
        g.setColour (theme::amber);
        g.drawText (juce::String (juce::roundToInt (group->score)) + " %", juce::Rectangle<float> (x + 4.0f, header.getY(), 60.0f, 16.0f),
                    juce::Justification::centredLeft);
    }

    const auto status = state.statusOf (*group);
    if (status != AppState::Status::toCheck)
    {
        const juce::String text = status == AppState::Status::keepAll ? juce::String::fromUTF8 ("VALIDÉ · TOUS GARDÉS")
                                                                      : juce::String::fromUTF8 ("VALIDÉ");
        const auto w = juce::GlyphArrangement::getStringWidth (theme::label(), text) + 20.0f;
        theme::drawLedLabel (g, header.getRight() - w, header.getY() + 8.0f, theme::lime, text);
    }

    g.setColour (theme::text);
    g.setFont (theme::title (19.0f));
    g.drawText (group->name, header.withTrimmedTop (16.0f), juce::Justification::centredLeft, true);

    const auto explanation = group->type == GroupType::exact ? juce::String::fromUTF8 ("Même son à l'identique : un seul exemplaire suffit.")
                           : group->type == GroupType::near  ? juce::String::fromUTF8 ("Sons très proches : écoutez avant de choisir.")
                                                             : juce::String::fromUTF8 ("Même nom, sons différents : en général on garde tout.");
    g.setColour (theme::textDim);
    g.setFont (theme::body (12.0f));
    g.drawText (explanation, header.withTrimmedTop (16.0f), juce::Justification::centredRight, true);

    g.setColour (theme::border);
    g.fillRect (juce::Rectangle<float> (20.0f, 62.0f, (float) getWidth() - 40.0f, 1.0f));
}

//==============================================================================
DuplicatesPage::DuplicatesPage (AppState& s) : state (s), comparator (s)
{
    setWantsKeyboardFocus (true);

    for (auto* chip : { &chipAll, &chipExact, &chipNear, &chipName })
    {
        chip->setClickingTogglesState (false);
        addAndMakeVisible (chip);
    }

    chipAll.onClick   = [this] { setFilter (Filter::all); };
    chipExact.onClick = [this] { setFilter (Filter::exact); };
    chipNear.onClick  = [this] { setFilter (Filter::near); };
    chipName.onClick  = [this] { setFilter (Filter::sameName); };

    onlyToCheck.onClick = [this] { applyFilters(); };
    addAndMakeVisible (onlyToCheck);

    search.setTextToShowWhenEmpty (juce::String::fromUTF8 ("Rechercher un nom…"), theme::textDim);
    search.setFont (theme::body());
    search.setIndents (8, 7);
    search.onTextChange = [this] { applyFilters(); };
    addAndMakeVisible (search);

    list.setRowHeight (46);
    list.setColour (juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    list.setWantsKeyboardFocus (true);
    addAndMakeVisible (list);

    checkAllButton.onClick = [this]
    {
        const auto allChecked = ! visible.empty() && std::all_of (visible.begin(), visible.end(), [this] (int i)
                                                                   { return checked.count (results->groups[(size_t) i].key) > 0; });
        for (auto i : visible)
        {
            if (allChecked) checked.erase (results->groups[(size_t) i].key);
            else            checked.insert (results->groups[(size_t) i].key);
        }
        list.repaint();
        updateBulkBar();
    };

    theme::makePrimary (bulkButton);
    bulkButton.onClick = [this]
    {
        if (results == nullptr)
            return;

        // Version conseillée : le meilleur exemplaire ; pour « même nom », garder tous les sons.
        for (auto& g : results->groups)
            if (checked.count (g.key) > 0)
            {
                if (g.type == GroupType::sameName) state.keepAll (g);
                else                               state.keep (g, results->sounds[(size_t) g.members.front()].path);
            }

        checked.clear();
        updateBulkBar();
    };

    addAndMakeVisible (checkAllButton);
    addAndMakeVisible (bulkButton);

    clearFiltersButton.onClick = [this]
    {
        search.clear();
        onlyToCheck.setToggleState (false, juce::dontSendNotification);
        setFilter (Filter::all);
    };
    addChildComponent (clearFiltersButton);

    comparator.onDecision = [this] { selectNextToCheck(); };
    addAndMakeVisible (comparator);

    state.addChangeListener (this);
    changeListenerCallback (nullptr);
}

DuplicatesPage::~DuplicatesPage()
{
    state.removeChangeListener (this);
}

void DuplicatesPage::visibilityChanged()
{
    if (! isVisible())
        comparator.stopPlayback();
}

const DuplicateGroup* DuplicatesPage::groupAt (int row) const
{
    if (results == nullptr || row < 0 || row >= (int) visible.size())
        return nullptr;
    return &results->groups[(size_t) visible[(size_t) row]];
}

void DuplicatesPage::changeListenerCallback (juce::ChangeBroadcaster*)
{
    if (state.getResults() != results)
    {
        results = state.getResults();
        std::set<juce::String> stillThere;
        if (results != nullptr)
            for (auto& g : results->groups)
                if (checked.count (g.key) > 0)
                    stillThere.insert (g.key);
        checked = std::move (stillThere);
    }

    applyFilters();
}

void DuplicatesPage::setFilter (Filter f)
{
    filter = f;
    applyFilters();
}

void DuplicatesPage::applyFilters()
{
    visible.clear();
    int counts[4] = { 0, 0, 0, 0 };
    const auto query = search.getText().trim().toLowerCase();

    if (results != nullptr)
    {
        for (int i = 0; i < (int) results->groups.size(); ++i)
        {
            const auto& g = results->groups[(size_t) i];

            if (onlyToCheck.getToggleState() && state.statusOf (g) != AppState::Status::toCheck)
                continue;

            if (query.isNotEmpty())
            {
                bool match = false;
                for (auto m : g.members)
                    match = match || results->sounds[(size_t) m].getFile().getFileName().toLowerCase().contains (query);
                if (! match)
                    continue;
            }

            ++counts[0];
            ++counts[1 + (int) g.type];

            const auto wanted = filter == Filter::all
                             || (filter == Filter::exact && g.type == GroupType::exact)
                             || (filter == Filter::near && g.type == GroupType::near)
                             || (filter == Filter::sameName && g.type == GroupType::sameName);
            if (wanted)
                visible.push_back (i);
        }
    }

    chipAll.setButtonText ("Tous  " + juce::String (counts[0]));
    chipExact.setButtonText ("Exacts  " + juce::String (counts[1]));
    chipNear.setButtonText ("Quasi  " + juce::String (counts[2]));
    chipName.setButtonText (juce::String::fromUTF8 ("Même nom  ") + juce::String (counts[3]));
    chipAll.setToggleState (filter == Filter::all, juce::dontSendNotification);
    chipExact.setToggleState (filter == Filter::exact, juce::dontSendNotification);
    chipNear.setToggleState (filter == Filter::near, juce::dontSendNotification);
    chipName.setToggleState (filter == Filter::sameName, juce::dontSendNotification);

    list.updateContent();

    // Garde la sélection sur le même groupe si possible.
    int selectRow = -1;
    for (int r = 0; r < (int) visible.size(); ++r)
        if (results->groups[(size_t) visible[(size_t) r]].key == selectedKey)
            selectRow = r;

    if (selectRow < 0 && ! visible.empty())
        selectRow = 0;

    if (selectRow >= 0)
        list.selectRow (selectRow, false, true);
    else
        list.deselectAllRows();

    comparator.setGroup (groupAt (selectRow));

    const auto hasGroups = results != nullptr && ! results->groups.empty();
    clearFiltersButton.setVisible (hasGroups && visible.empty());
    updateBulkBar();
    list.repaint();
    repaint();
}

void DuplicatesPage::selectNextToCheck()
{
    const auto current = list.getSelectedRow();

    for (int step = 1; step <= (int) visible.size(); ++step)
    {
        const auto r = (current + step) % (int) visible.size();
        if (auto* g = groupAt (r); g != nullptr && state.statusOf (*g) == AppState::Status::toCheck)
        {
            list.selectRow (r);
            return;
        }
    }
}

void DuplicatesPage::updateBulkBar()
{
    bulkButton.setEnabled (! checked.empty());
    bulkButton.setButtonText (checked.empty() ? juce::String::fromUTF8 ("Valider la version conseillée")
                                              : juce::String::fromUTF8 ("Valider la version conseillée (") + juce::String ((int) checked.size()) + ")");
    repaint (bulkBar);
}

void DuplicatesPage::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    const auto* group = groupAt (row);
    if (group == nullptr)
        return;

    auto r = juce::Rectangle<float> ((float) w, (float) h).reduced (0.0f, 2.0f);

    if (selected)
    {
        g.setColour (theme::raised);
        g.fillRoundedRectangle (r, theme::smallRadius);
        g.setColour (theme::lime);
        g.fillRect (r.withWidth (2.0f).reduced (0.0f, 6.0f));
    }

    // Case à cocher.
    const auto box = juce::Rectangle<float> (12.0f, r.getCentreY() - 7.0f, 14.0f, 14.0f);
    const auto isChecked = checked.count (group->key) > 0;
    g.setColour (isChecked ? theme::lime : theme::background);
    g.fillRoundedRectangle (box, 3.0f);
    g.setColour (isChecked ? theme::lime : theme::border.brighter (0.3f));
    g.drawRoundedRectangle (box, 3.0f, 1.0f);
    if (isChecked)
    {
        juce::Path tick;
        tick.startNewSubPath (box.getX() + 3.0f, box.getCentreY());
        tick.lineTo (box.getX() + 6.0f, box.getBottom() - 3.5f);
        tick.lineTo (box.getRight() - 3.0f, box.getY() + 3.5f);
        g.setColour (theme::onLime);
        g.strokePath (tick, juce::PathStrokeType (1.8f));
    }

    const auto status = state.statusOf (*group);
    const auto colour = typeColour (group->type);
    theme::drawLed (g, { 40.0f, r.getY() + 14.0f }, colour, status == AppState::Status::toCheck);

    g.setFont (theme::bold (13.0f));
    g.setColour (status == AppState::Status::toCheck ? theme::text : theme::textDim);
    g.drawText (group->name, juce::Rectangle<float> (52.0f, r.getY() + 4.0f, (float) w - 140.0f, 20.0f), juce::Justification::centredLeft, true);

    g.setFont (theme::label (9.5f));
    g.setColour (colour.withAlpha (status == AppState::Status::toCheck ? 1.0f : 0.5f));
    auto sub = DuplicateFinder::typeLabel (group->type) + juce::String::fromUTF8 ("  ·  ") + juce::String ((int) group->members.size()) + " FICHIERS";
    g.drawText (sub, juce::Rectangle<float> (52.0f, r.getY() + 24.0f, (float) w - 140.0f, 14.0f), juce::Justification::centredLeft, true);

    auto right = juce::Rectangle<float> ((float) w - 84.0f, r.getY(), 76.0f, r.getHeight());

    if (status != AppState::Status::toCheck)
    {
        theme::drawLedLabel (g, right.getX() + 8.0f, r.getCentreY(), theme::lime, juce::String::fromUTF8 ("VALIDÉ"));
    }
    else if (group->type == GroupType::near)
    {
        g.setFont (theme::mono (13.0f));
        g.setColour (theme::amber);
        g.drawText (juce::String (juce::roundToInt (group->score)) + " %", right, juce::Justification::centredRight);
    }

    g.setColour (theme::border.withAlpha (0.6f));
    g.fillRect (juce::Rectangle<float> (12.0f, (float) h - 1.0f, (float) w - 24.0f, 1.0f));
}

void DuplicatesPage::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (e.x < 34)
    {
        if (auto* g = groupAt (row))
        {
            if (checked.count (g->key) > 0) checked.erase (g->key);
            else                            checked.insert (g->key);
        }
        list.repaintRow (row);
        updateBulkBar();
    }
}

void DuplicatesPage::selectedRowsChanged (int row)
{
    if (auto* g = groupAt (row))
    {
        selectedKey = g->key;
        comparator.setGroup (g);
    }
}

bool DuplicatesPage::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::spaceKey)
    {
        comparator.togglePlayback();
        return true;
    }

    if (key == juce::KeyPress::upKey || key == juce::KeyPress::downKey)
    {
        const auto delta = key == juce::KeyPress::upKey ? -1 : 1;
        const auto r = juce::jlimit (0, juce::jmax (0, (int) visible.size() - 1), list.getSelectedRow() + delta);
        list.selectRow (r);
        return true;
    }

    if (key == juce::KeyPress::escapeKey)
    {
        comparator.stopPlayback();
        return true;
    }

    return false;
}

void DuplicatesPage::resized()
{
    auto r = getLocalBounds().reduced (16);
    leftPane = r.removeFromLeft (listWidth);
    r.removeFromLeft (16);
    comparator.setBounds (r);

    auto left = leftPane;
    auto chips = left.removeFromTop (30);
    const auto chipWidths = { 76, 86, 80, 116 };
    auto it = chipWidths.begin();
    for (auto* chip : { &chipAll, &chipExact, &chipNear, &chipName })
    {
        chip->setBounds (chips.removeFromLeft (*it++).reduced (0, 1));
        chips.removeFromLeft (4);
    }

    left.removeFromTop (8);
    auto searchRow = left.removeFromTop (30);
    onlyToCheck.setBounds (searchRow.removeFromRight (110));
    searchRow.removeFromRight (8);
    search.setBounds (searchRow);
    left.removeFromTop (8);

    bulkBar = left.removeFromBottom (48);
    auto bar = bulkBar.reduced (0, 8);
    checkAllButton.setBounds (bar.removeFromLeft (110));
    bar.removeFromLeft (8);
    bulkButton.setBounds (bar);

    list.setBounds (left);
    emptyArea = left;
    clearFiltersButton.setBounds (left.withSizeKeepingCentre (160, 30).translated (0, 30));
}

void DuplicatesPage::paint (juce::Graphics& g)
{
    // Volet gauche.
    g.setColour (theme::panel);
    g.fillRoundedRectangle (list.getBounds().toFloat().expanded (6.0f), theme::radius);

    if (! visible.empty())
        return;

    g.setFont (theme::body());
    g.setColour (theme::textDim);
    auto area = emptyArea.toFloat();

    if (results == nullptr || results->sounds.empty())
    {
        g.drawFittedText (juce::String::fromUTF8 ("Aucun scan pour l'instant.\nAjoutez un dossier dans la page Bibliothèque."),
                          area.toNearestInt(), juce::Justification::centred, 3);
    }
    else if (results->groups.empty())
    {
        const auto text = juce::String::fromUTF8 ("BIBLIOTHÈQUE PROPRE : AUCUN DOUBLON");
        const auto w = juce::GlyphArrangement::getStringWidth (theme::label(), text) + 18.0f;
        theme::drawLedLabel (g, area.getCentreX() - w / 2.0f, area.getCentreY() - 12.0f, theme::lime, text);
        g.setFont (theme::mono (11.5f));
        g.setColour (theme::textDim);
        g.drawText ("dernier scan " + theme::formatDate (state.getSettings().lastScan),
                    area.withY (area.getCentreY() + 4.0f).withHeight (18.0f), juce::Justification::centredTop);
    }
    else
    {
        g.drawText (juce::String::fromUTF8 ("Aucun résultat avec ces filtres"),
                    area.withSizeKeepingCentre (area.getWidth(), 20.0f).translated (0.0f, -10.0f), juce::Justification::centred);
    }
}
