#include "MapPage.h"

using namespace dko;

namespace
{
    constexpr int playIdBase   = 700000;
    constexpr int sideWidth    = 300;
    constexpr int chipHeight   = 24;
    constexpr int minChipWidth = 104;
    constexpr int numSimilar   = 10;
    constexpr float maxZoom    = 40.0f;
    constexpr double hoverSeconds = 0.22;

    double now()   { return juce::Time::getMillisecondCounterHiRes() / 1000.0; }

    juce::String nameOf (const ScanResults& r, int i)
    {
        return juce::isPositiveAndBelow (i, (int) r.sounds.size()) ? r.sounds[(size_t) i].getName() : juce::String();
    }
}

//==============================================================================
MapPage::Chip::Chip (MapPage& o, int c) : juce::Button (Category::name (c)), owner (o), category (c)
{
    setClickingTogglesState (false);
    setTooltip (juce::String::fromUTF8 ("Clic : n'afficher que cette famille (plusieurs possibles) · nouveau clic : l'enlever"));
}

void MapPage::Chip::paintButton (juce::Graphics& g, bool over, bool)
{
    const auto on = owner.isCategoryShown (category);
    const auto colour = theme::categoryColour (category);
    auto r = getLocalBounds().toFloat().reduced (0.5f);

    g.setColour (over ? theme::raised.brighter (0.08f) : theme::raised.withAlpha (on ? 1.0f : 0.5f));
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);

    theme::drawLed (g, { r.getX() + 12.0f, r.getCentreY() }, colour, on, 7.0f);
    g.setFont (theme::body (11.5f));
    g.setColour (on ? theme::text : theme::textDim);
    auto text = r.withTrimmedLeft (22.0f).withTrimmedRight (6.0f);
    g.drawText (getButtonText(), text, juce::Justification::centredLeft);
    g.setFont (theme::mono (10.5f));
    g.setColour (theme::textDim);
    g.drawText (juce::String (owner.counts[(size_t) category]), text, juce::Justification::centredRight);
}

//==============================================================================
MapPage::MapPage (AppState& s) : state (s)
{
    for (int c = 0; c < Category::count; ++c)
    {
        auto* chip = chips.add (new Chip (*this, c));
        chip->onClick = [this, c]
        {
            // Aucune choisie : tout est affiché. Clic : seulement celle-ci (et les autres choisies).
            pickedCategories[(size_t) c] = ! pickedCategories[(size_t) c];
            updateFilters();
        };
        chip->setTriggeredOnMouseDown (false);
        addAndMakeVisible (chip);
    }

    allChip.onClick = [this] { pickedCategories.fill (false); updateFilters(); };
    theme::makeChip (allChip);
    allChip.setClickingTogglesState (false);
    addAndMakeVisible (allChip);

    genreFilter.setTextWhenNothingSelected ("Tous les genres");
    genreFilter.onChange = [this] { updateFilters(); };
    addAndMakeVisible (genreFilter);

    search.setTextToShowWhenEmpty (juce::String::fromUTF8 ("Rechercher un nom…"), theme::textDim);
    search.setFont (theme::body (13.0f));
    search.onTextChange = [this] { updateFilters(); };
    search.onEscapeKey = [this] { search.clear(); updateFilters(); };
    addAndMakeVisible (search);

    onlyLibrary.setTooltip (juce::String::fromUTF8 ("N'affiche que les sons gardés pour la bibliothèque propre (sans les doublons écartés)"));
    onlyLibrary.onClick = [this] { updateFilters(); };
    addAndMakeVisible (onlyLibrary);

    theme::makePrimary (playButton);
    playButton.onClick = [this] { playSound (selected); };
    sortButton.setTooltip (juce::String::fromUTF8 ("Ouvre la page Tri sur la catégorie de ce son, pour la corriger si besoin"));
    addChildComponent (playButton);

    zoomIn.setTooltip ("Zoomer (ou molette)");
    zoomOut.setTooltip (juce::String::fromUTF8 ("Dézoomer (ou molette)"));
    zoomFit.setTooltip (juce::String::fromUTF8 ("Revenir à la carte entière (ou double-clic dans le vide)"));
    theme::makeSolid (toTrackButton);
    toTrackButton.setTooltip (juce::String::fromUTF8 ("Mettre ce son sur la piste choisie (ou cliquez la flèche d'une piste)"));
    toTrackButton.onClick = [this] { if (kit != nullptr) assignToTrack (kit->getSelectedTrack()); };
    addChildComponent (toTrackButton);

    theme::makeChip (favouritesChip);
    favouritesChip.setClickingTogglesState (false);
    favouritesChip.setTooltip (juce::String::fromUTF8 ("N'afficher que vos sons favoris (cœur)"));
    favouritesChip.onClick = [this] { favouritesOnly = ! favouritesOnly; favouritesChip.setToggleState (favouritesOnly, juce::dontSendNotification); updateFilters(); };
    addAndMakeVisible (favouritesChip);

    theme::makeChip (loopsChip);
    loopsChip.setClickingTogglesState (false);
    loopsChip.setTooltip (juce::String::fromUTF8 ("La carte montre les sons seuls (one-shots). Allumé : seulement les boucles"));
    loopsChip.onClick = [this] { loopsOnly = ! loopsOnly; loopsChip.setToggleState (loopsOnly, juce::dontSendNotification); updateFilters(); };
    addAndMakeVisible (loopsChip);

    setWantsKeyboardFocus (true);

    zoomIn.onClick  = [this] { canvas.zoomBy (1.6f, canvas.getLocalBounds().getCentre().toFloat()); };
    zoomOut.onClick = [this] { canvas.zoomBy (1.0f / 1.6f, canvas.getLocalBounds().getCentre().toFloat()); };
    zoomFit.onClick = [this] { canvas.resetView(); };

    for (auto* b : { &discButton, &globeButton })
    {
        theme::makeChip (*b);
        b->setClickingTogglesState (false);
        addAndMakeVisible (*b);
    }
    discButton.setTooltip ("Carte en disque");
    globeButton.setTooltip ("Carte en globe 3D : glissez pour la faire tourner (clic droit ou dans le vide)");
    discButton.setToggleState (true, juce::dontSendNotification);
    const auto setGlobe = [this] (bool on)
    {
        canvas.setGlobe (on);
        discButton.setToggleState (! on, juce::dontSendNotification);
        globeButton.setToggleState (on, juce::dontSendNotification);
    };
    discButton.onClick = [setGlobe] { setGlobe (false); };
    globeButton.onClick = [setGlobe] { setGlobe (true); };



    addAndMakeVisible (canvas);
    addAndMakeVisible (similar);
    addAndMakeVisible (zoomIn);
    addAndMakeVisible (zoomOut);
    addAndMakeVisible (zoomFit);
    addAndMakeVisible (simBar);

    state.addChangeListener (this);
}

MapPage::~MapPage()
{
    state.removeChangeListener (this);
    if (kit != nullptr)
        kit->removeChangeListener (this);
}

void MapPage::setKitModel (KitModel* k)
{
    if (kit != nullptr)
        kit->removeChangeListener (this);
    kit = k;
    if (kit != nullptr)
        kit->addChangeListener (this);
}

void MapPage::assignToTrack (int track)
{
    if (kit == nullptr || results == nullptr || ! juce::isPositiveAndBelow (selected, (int) results->sounds.size())
        || ! juce::isPositiveAndBelow (track, (int) kit->get().tracks.size()))
        return;

    const auto path = results->sounds[(size_t) selected].path;
    const auto category = categories[(size_t) selected];
    kit->edit ([track, path, category] (dko::Kit& k)
    {
        k.tracks[(size_t) track].sample = path;
        k.tracks[(size_t) track].category = category;
    });
    kit->selectTrack (track);
    if (onAssigned)
        onAssigned (track);
}

bool MapPage::keyPressed (const juce::KeyPress& key)
{
    if (key.getKeyCode() == juce::KeyPress::leftKey)   return stepSimilar (-1);
    if (key.getKeyCode() == juce::KeyPress::rightKey)  return stepSimilar (1);
    return false;
}

bool MapPage::stepSimilar (int direction)
{
    // Historique affiché : on parcourt les sons visités, dans l'ordre.
    if (simBar.history.getToggleState() && ! history.empty())
    {
        historyPos = juce::jlimit (0, (int) history.size() - 1, (historyPos < 0 ? (int) history.size() - 1 : historyPos) + direction);
        select (history[(size_t) historyPos], true, false);
        if (map != nullptr && map->points[(size_t) selected].placed)
            canvas.centreOn ({ map->points[(size_t) selected].x, map->points[(size_t) selected].y }, canvas.getZoom());
        return true;
    }

    if (neighbours.empty())
        return false;

    int k = -1;
    for (int i = 0; i < (int) neighbours.size(); ++i)
        if (neighbours[(size_t) i].index == previewed)
            k = i;

    k = juce::jlimit (0, (int) neighbours.size() - 1, k < 0 ? (direction > 0 ? 0 : (int) neighbours.size() - 1) : k + direction);
    previewed = neighbours[(size_t) k].index;
    playSound (previewed);
    canvas.repaint();
    similar.repaint();
    simBar.repaint();
    return true;
}

void MapPage::visibilityChanged()
{
    if (isVisible())
    {
        state.requestMap();
        refreshData();
        startTimerHz (30);
    }
    else
    {
        stopTimer();
        if (playingSound >= 0 && isPlaying (playingSound))
            state.stop();
        playingSound = -1;
    }
}

void MapPage::changeListenerCallback (juce::ChangeBroadcaster* source)
{
    if (! isVisible())
        return;

    // Le kit a changé (son mis sur une piste, réglage…) : seuls les points des pistes bougent.
    if (kit != nullptr && source == kit)
    {
        canvas.repaint();
        return;
    }

    state.requestMap();
    refreshData();
}

void MapPage::refreshData()
{
    const auto newMap = state.getMap();
    const auto newResults = state.getResults();
    const auto changed = newMap != map || newResults != results;

    // Le sélectionné est gardé par son chemin, au cas où les indices changent après un scan.
    juce::String selectedPath;
    if (results != nullptr && juce::isPositiveAndBelow (selected, (int) results->sounds.size()))
        selectedPath = results->sounds[(size_t) selected].path;

    map = newMap;
    results = newResults;

    if (changed)
    {
        indexOfPath.clear();
        history.clear();
        historyPos = -1;
        if (results != nullptr)
            for (int i = 0; i < (int) results->sounds.size(); ++i)
                indexOfPath[results->sounds[(size_t) i].path] = i;
    }

    // Genres : la liste peut changer quand l'utilisateur modifie ses mots-clés.
    const auto genres = state.genreNames();
    if (genreFilter.getNumItems() != genres.size() + 1)
    {
        const auto previous = genreFilter.getText();
        genreFilter.clear (juce::dontSendNotification);
        genreFilter.addItem ("Tous les genres", 1);
        genreFilter.addItemList (genres, 2);
        const auto idx = genres.indexOf (previous);
        genreFilter.setSelectedId (idx >= 0 ? idx + 2 : 1, juce::dontSendNotification);
    }

    if (changed)
    {
        selected = -1;
        previewed = -1;
        hovered = -1;
        neighbours.clear();

        if (results != nullptr && selectedPath.isNotEmpty())
            for (int i = 0; i < (int) results->sounds.size(); ++i)
                if (results->sounds[(size_t) i].path == selectedPath)
                    selected = i;
    }

    updateFilters();
    resized();
    repaint();
}

void MapPage::updateFilters()
{
    const auto n = results != nullptr ? (int) results->sounds.size() : 0;
    visible.assign ((size_t) n, 0);
    matches.assign ((size_t) n, 0);
    categories.assign ((size_t) n, Category::unsorted);
    counts.fill (0);

    const auto words = juce::StringArray::fromTokens (search.getText().toLowerCase(), " _-.", "");
    searching = ! search.getText().trim().isEmpty();
    const auto genre = genreFilter.getSelectedId() > 1 ? genreFilter.getText() : juce::String();

    // Boucle ou son seul : calculé une fois par résultat de scan.
    if (loopsOf != results || (int) loops.size() != n)
    {
        loopsOf = results;
        loops.assign ((size_t) n, 0);
        for (int i = 0; i < n; ++i)
            loops[(size_t) i] = dko::Classifier::isLikelyLoop (results->sounds[(size_t) i]) ? 1 : 0;
    }

    // Sons toujours dessinés, même carte dézoomée : ceux du kit et les favoris.
    std::set<juce::String> inKit;
    if (kit != nullptr)
        for (auto& t : kit->get().tracks)
            if (t.sample.isNotEmpty())
                inKit.insert (t.sample);
    pinned.assign ((size_t) n, 0);
    numVisible = 0;

    for (int i = 0; i < n; ++i)
    {
        const auto placed = map != nullptr && map->points[(size_t) i].placed;
        categories[(size_t) i] = state.categoryOf (i);

        if (! placed || (onlyLibrary.getToggleState() && ! state.isInLibrary (i)))
            continue;
        if (favouritesOnly && ! state.isFavourite (results->sounds[(size_t) i].path))
            continue;
        if (genre.isNotEmpty() && state.genreOfKit (state.kitOf (i)) != genre)
            continue;

        if (loops[(size_t) i] != (loopsOnly ? 1 : 0))
            continue;

        ++counts[(size_t) categories[(size_t) i]];
        if (! isCategoryShown (categories[(size_t) i]))
            continue;

        if (searching)
        {
            const auto name = results->sounds[(size_t) i].getName().toLowerCase();
            bool all = true;
            for (auto& w : words)
                if (w.isNotEmpty() && ! name.contains (w))
                    all = false;
            matches[(size_t) i] = all ? 1 : 0;
        }

        if (inKit.count (results->sounds[(size_t) i].path) > 0 || state.isFavourite (results->sounds[(size_t) i].path))
            pinned[(size_t) i] = 1;
        ++numVisible;
        visible[(size_t) i] = 1;
    }

    if (selected >= 0)
        neighbours = state.similarTo (selected, numSimilar, onlyLibrary.getToggleState());

    for (auto* c : chips)
        c->repaint();

    updateSelectionButtons();
    canvas.invalidate();
    similar.repaint();
    repaint (side);
}

bool MapPage::isCategoryShown (int c) const
{
    for (auto p : pickedCategories)
        if (p)
            return pickedCategories[(size_t) c];
    return true;
}

juce::Colour MapPage::colourOf (int sound) const
{
    return theme::categoryColour (juce::isPositiveAndBelow (sound, (int) categories.size()) ? categories[(size_t) sound] : Category::unsorted);
}

float MapPage::animationTime() const
{
    return state.getSettings().reduceAnimations ? 1.0e6f : 1.0f;
}

void MapPage::focusSound (int sound)
{
    refreshData();
    select (sound, false);

    if (map != nullptr && juce::isPositiveAndBelow (sound, (int) map->points.size()) && map->points[(size_t) sound].placed)
        canvas.centreOn ({ map->points[(size_t) sound].x, map->points[(size_t) sound].y }, 4.0f);
}

void MapPage::updateSelectionButtons()
{
    const auto has = results != nullptr && juce::isPositiveAndBelow (selected, (int) results->sounds.size());
    const auto fav = has && state.isFavourite (results->sounds[(size_t) selected].path);
    simBar.heart.setEnabled (has);
    simBar.folder.setEnabled (has);
    simBar.heart.setToggleState (fav, juce::dontSendNotification);
    simBar.heart.icon = fav ? 11 : 10;
    simBar.heart.repaint();
    toTrackButton.setVisible (has && kit != nullptr);
    if (onSelectionColour)
        onSelectionColour (has ? colourOf (selected) : juce::Colours::transparentBlack);
    simBar.repaint();
}

void MapPage::select (int sound, bool playIt, bool remember)
{
    if (results == nullptr || ! juce::isPositiveAndBelow (sound, (int) results->sounds.size()))
        return;

    // Historique : chaque nouveau son choisi s'ajoute (30 au plus).
    if (remember && (history.empty() || history.back() != sound))
    {
        history.push_back (sound);
        if (history.size() > 30)
            history.erase (history.begin());
        historyPos = (int) history.size() - 1;
    }

    selected = sound;
    previewed = -1;
    selectStart = now();
    neighbours = state.similarTo (sound, numSimilar, onlyLibrary.getToggleState());

    if (playIt)
        playSound (sound);

    // Échange à chaud : le son choisi remplace celui de la piste (Ctrl/Cmd+Z pour revenir).
    if (kit != nullptr && juce::isPositiveAndBelow (hotSwapTrack, (int) kit->get().tracks.size())
        && kit->get().tracks[(size_t) hotSwapTrack].sample != results->sounds[(size_t) sound].path)
        assignToTrack (hotSwapTrack);

    updateSelectionButtons();
    resized();
    repaint();
}

bool MapPage::isPlaying (int sound) const
{
    return sound >= 0 && state.getPlayer().isPlaying() && state.getPlayer().getPlayingId() == playIdBase + sound;
}

void MapPage::playSound (int sound)
{
    if (results == nullptr || ! juce::isPositiveAndBelow (sound, (int) results->sounds.size()))
        return;

    playingSound = sound;
    const auto id = playIdBase + sound;
    state.loadClip (results->sounds[(size_t) sound].path, [this, id] (std::shared_ptr<const AudioClip> clip)
    {
        if (playingSound + playIdBase == id && clip != nullptr)
            state.play (clip, clip->onset, id);
    });
}

void MapPage::dragOut (int sound, juce::Component* source)
{
    if (results == nullptr || ! juce::isPositiveAndBelow (sound, (int) results->sounds.size()))
        return;

    const auto file = results->sounds[(size_t) sound].getFile();
    if (file.existsAsFile())
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, source);
}

void MapPage::timerCallback()
{
    // Animation : survol, sélection, son en cours. Rien à redessiner si tout est calme.
    const auto t = now();
    const auto animating = (hovered >= 0 && t - hoverStart < hoverSeconds + 0.05)
                        || (selected >= 0 && t - selectStart < 0.6)
                        || (playingSound >= 0 && state.getPlayer().isPlaying())
                        || state.isMapping();

    if (playingSound >= 0 && ! state.getPlayer().isPlaying())
    {
        playingSound = -1;
        canvas.repaint();
        similar.repaint();
    }

    if (animating && ! state.getSettings().reduceAnimations)
    {
        canvas.repaint();
        similar.repaint();
    }
    else if (state.isMapping())
    {
        canvas.repaint();
    }
}

//==============================================================================
void MapPage::resized()
{
    auto r = getLocalBounds();
    side = r.removeFromRight (sideWidth);
    // Pastilles de catégorie : sur une ligne si la place suffit, sinon sur deux.
    const auto chipsWidth = r.getWidth() - 40 - 54 - 104;
    const auto perRow = chipsWidth / (minChipWidth + 5) >= Category::count ? Category::count : (Category::count + 1) / 2;
    const auto chipWidth = juce::jmin (130, (chipsWidth - 5 * (perRow - 1)) / perRow);
    const auto chipRows = (Category::count + perRow - 1) / perRow;
    filterBar = r.removeFromTop (20 + 30 + 10 + chipRows * (chipHeight + 5));

    auto f = filterBar.reduced (20, 10);
    auto top = f.removeFromTop (30);
    search.setBounds (top.removeFromLeft (juce::jmin (260, top.getWidth() / 3)));
    top.removeFromLeft (10);
    genreFilter.setBounds (top.removeFromLeft (170));
    top.removeFromLeft (14);
    onlyLibrary.setBounds (top.removeFromLeft (260));

    f.removeFromTop (10);
    allChip.setBounds (f.getX(), f.getY(), 48, chipHeight);
    for (int i = 0; i < chips.size(); ++i)
        chips[i]->setBounds (f.getX() + 54 + (i % perRow) * (chipWidth + 5), f.getY() + (i / perRow) * (chipHeight + 5), chipWidth, chipHeight);
    favouritesChip.setBounds (f.getX() + 54 + perRow * (chipWidth + 5) + 4, f.getY(), 96, chipHeight);
    loopsChip.setBounds (favouritesChip.getBounds().translated (0, chipHeight + 5));

    canvas.setBounds (r.withTrimmedLeft (16).withTrimmedRight (16).withTrimmedBottom (16));

    // Zoom : barre verticale à part, au milieu du bord droit de la carte.
    auto z = juce::Rectangle<int> (canvas.getRight() - 16 - 38, canvas.getBounds().getCentreY() - 64, 38, 128);
    zoomIn.setBounds (z.removeFromTop (38));
    z.removeFromTop (7);
    zoomOut.setBounds (z.removeFromTop (38));
    z.removeFromTop (7);
    zoomFit.setBounds (z.removeFromTop (38));

    // Interrupteur Disque / Globe : tout petit, en haut à droite, dans le cadre de la carte.
    auto sw = juce::Rectangle<int> (canvas.getRight() - 12 - 116, canvas.getY() + 12, 116, 22);
    discButton.setBounds (sw.removeFromLeft (58));
    globeButton.setBounds (sw);
    discButton.toFront (false);
    globeButton.toFront (false);

    // Similarité : en bas de la carte, séparée du zoom.
    simBar.setBounds (canvas.getBounds().reduced (20, 16).removeFromBottom (54).withTrimmedRight (52));

    auto s = side.reduced (18, 18);
    info = s.removeFromTop (selected >= 0 ? 214 : 110);
    playButton.setVisible (selected >= 0);
    playButton.setBounds (info.withTrimmedTop (info.getHeight() - 44).removeFromLeft (130));
    toTrackButton.setBounds (info.withTrimmedTop (info.getHeight() - 44).withTrimmedLeft (140).removeFromLeft (110));
    s.removeFromTop (14);
    similarHeader = s.removeFromTop (28);
    similar.setBounds (s.removeFromTop (juce::jmin (s.getHeight(), SimilarList::rowHeight * numSimilar)));
}

void MapPage::paint (juce::Graphics& g)
{
    g.fillAll (theme::background);

    g.setColour (theme::border);
    g.fillRect (filterBar.getX(), filterBar.getBottom() - 1, filterBar.getWidth(), 1);

    // Panneau de droite : posé sur le fond, séparé par une fine ligne.
    theme::drawLine (g, side.toFloat(), true);

    auto in = info;
    if (selected >= 0 && results != nullptr)
    {
        const auto& s = results->sounds[(size_t) selected];
        theme::drawPill (g, (float) in.getX(), (float) in.getY() + 12.0f, colourOf (selected), Category::name (categories[(size_t) selected]));
        in.removeFromTop (30);
        g.setColour (theme::text);
        g.setFont (theme::title (24.0f));
        g.drawFittedText (s.getName(), in.removeFromTop (34), juce::Justification::centredLeft, 1);

        g.setFont (theme::mono (11.5f));
        g.setColour (theme::textDim);
        const auto kit = juce::File (state.kitOf (selected)).getFileName();
        const auto genre = state.genreOfKit (state.kitOf (selected));
        g.drawFittedText (kit + (genre.isNotEmpty() ? "  ·  " + genre : juce::String()), in.removeFromTop (18), juce::Justification::centredLeft, 1);
        g.drawFittedText (theme::formatSeconds (s.duration) + "  ·  " + s.format + "  ·  " + theme::formatBytes (s.fileSize),
                          in.removeFromTop (18), juce::Justification::centredLeft, 1);

        g.setFont (theme::body (11.0f));
        g.drawText (juce::String::fromUTF8 ("Glissez le point vers Ableton pour l'utiliser seul."), info.withTrimmedTop (info.getHeight() - 70).withHeight (20),
                    juce::Justification::centredLeft);

        g.setFont (theme::label());
        g.setColour (theme::textDim);
        g.drawText (juce::String::fromUTF8 ("SONS SIMILAIRES"), similarHeader, juce::Justification::centredLeft);
        if (neighbours.empty())
        {
            g.setColour (theme::textDim);
            g.setFont (theme::body (12.0f));
            g.drawText (juce::String::fromUTF8 ("Aucun son comparable."), similarHeader.translated (0, 28), juce::Justification::centredLeft);
        }
    }
    else
    {
        g.setColour (theme::text);
        g.setFont (theme::bold (14.0f));
        g.drawText ("Explorer vos sons", in.removeFromTop (24), juce::Justification::centredLeft);
        g.setColour (theme::textDim);
        g.setFont (theme::body (12.5f));
        g.drawFittedText (juce::String::fromUTF8 ("Chaque point est un son. Plus deux points sont proches, plus les sons se ressemblent. "
                                                  "Cliquez un point pour l'écouter et voir ses voisins ; glissez-le vers Ableton pour l'utiliser."),
                          in, juce::Justification::topLeft, 5);
    }
}

//==============================================================================
// La carte

float MapPage::Canvas::globeRadius() const
{
    return (float) juce::jmin (getWidth(), getHeight()) * baseScale * 0.5f * zoom;
}

MapPage::Canvas::Vec3 MapPage::Canvas::toSphere (juce::Point<float> p) const
{
    // Projection azimutale à aires égales (Lambert), à l'envers : le centre du disque est
    // devant, son bord à l'arrière du globe. Densité régulière, voisins gardés.
    const auto dx = (p.x - 0.5f) / discRadius, dy = (p.y - 0.5f) / discRadius;
    const auto r = juce::jmin (1.0f, std::sqrt (dx * dx + dy * dy));
    if (r < 1.0e-6f)
        return { 0.0f, 0.0f, 1.0f };
    const auto c = 2.0f * std::asin (r);
    const auto s = std::sin (c) / juce::jmax (1.0e-6f, std::sqrt (dx * dx + dy * dy));
    return { dx * s, dy * s, std::cos (c) };
}

MapPage::Canvas::Vec3 MapPage::Canvas::rotated (Vec3 v) const
{
    const auto ca = std::cos (yaw), sa = std::sin (yaw), cb = std::cos (pitch), sb = std::sin (pitch);
    const auto x1 = v.x * ca + v.z * sa, z1 = -v.x * sa + v.z * ca;
    return { x1, v.y * cb - z1 * sb, v.y * sb + z1 * cb };
}

float MapPage::Canvas::depthOf (juce::Point<float> p) const
{
    return globe ? rotated (toSphere (p)).z : 1.0f;
}

bool MapPage::Canvas::isFront (int sound) const
{
    if (! globe || owner.map == nullptr || ! juce::isPositiveAndBelow (sound, (int) owner.map->points.size()))
        return true;
    const auto& pt = owner.map->points[(size_t) sound];
    return depthOf ({ pt.x, pt.y }) > 0.0f;
}

void MapPage::Canvas::setGlobe (bool on)
{
    if (on == globe)
        return;
    globe = on;
    zoom = 1.0f;
    centre = { 0.5f, 0.5f };
    yaw = pitch = 0.0f;
    invalidate();
}

juce::Point<float> MapPage::Canvas::toScreen (juce::Point<float> p) const
{
    if (globe)
    {
        const auto v = rotated (toSphere (p));
        const auto R = globeRadius();
        return { getWidth() * 0.5f + v.x * R, getHeight() * 0.5f + v.y * R };
    }
    const auto side = (float) juce::jmin (getWidth(), getHeight()) * baseScale;
    return { getWidth() * 0.5f + (p.x - centre.x) * side * zoom,
             getHeight() * 0.5f + (p.y - centre.y) * side * zoom };
}

juce::Point<float> MapPage::Canvas::toMap (juce::Point<float> s) const
{
    const auto side = juce::jmax (1.0f, (float) juce::jmin (getWidth(), getHeight()) * baseScale);
    return { centre.x + (s.x - getWidth() * 0.5f) / (side * zoom),
             centre.y + (s.y - getHeight() * 0.5f) / (side * zoom) };
}

float MapPage::Canvas::dotRadius() const
{
    // Petits points quand la carte est pleine, plus gros quand on zoome ou qu'il y a peu de sons.
    const auto n = owner.map != nullptr ? (float) owner.map->points.size() : 1.0f;
    const auto side = (float) juce::jmin (getWidth(), getHeight()) * baseScale * (globe ? 1.4f : 1.0f);
    const auto spacing = side * zoom / std::sqrt (juce::jmax (1.0f, n));
    return juce::jlimit (1.4f, 6.0f, spacing * 0.22f);
}

void MapPage::Canvas::centreOn (juce::Point<float> p, float newZoom)
{
    zoom = juce::jlimit (1.0f, maxZoom, juce::jmax (zoom, newZoom));
    centre = p;
    if (globe)
    {
        // Le globe tourne pour amener le son devant.
        const auto v = toSphere (p);
        yaw = std::atan2 (-v.x, v.z);
        pitch = std::atan2 (v.y, std::sqrt (v.x * v.x + v.z * v.z));
        zoom = juce::jmin (zoom, 3.0f);
    }
    invalidate();
}

void MapPage::Canvas::zoomBy (float factor, juce::Point<float> around)
{
    if (globe)
    {
        zoom = juce::jlimit (1.0f, 6.0f, zoom * factor);
        invalidate();
        return;
    }
    const auto before = toMap (around);
    zoom = juce::jlimit (1.0f, maxZoom, zoom * factor);
    const auto after = toMap (around);
    centre += before - after;

    if (zoom <= 1.0f)
        centre = { 0.5f, 0.5f };

    invalidate();
}

int MapPage::Canvas::soundAt (juce::Point<float> screen) const
{
    if (owner.map == nullptr)
        return -1;

    const auto& pts = owner.map->points;
    const auto reach = juce::jmax (8.0f, dotRadius() + 4.0f);
    auto best = reach * reach;
    int found = -1;

    for (int i = 0; i < (int) pts.size(); ++i)
    {
        if (lodFade (i) <= 0.0f || ! isFront (i))
            continue;

        const auto p = toScreen ({ pts[(size_t) i].x, pts[(size_t) i].y });
        const auto d = p.getDistanceSquaredFrom (screen);

        if (d < best)
        {
            best = d;
            found = i;
        }
    }

    return found;
}

float MapPage::Canvas::lodFade (int i) const
{
    // Niveau de détail : carte entière = au plus ~pointBudget points ; en zoomant, les points
    // manquants apparaissent peu à peu (toujours les mêmes, dans un ordre fixe), en fondu.
    if (! owner.isVisibleSound (i))
        return 0.0f;
    if (lodKeep >= 1.0f || i == owner.selected || owner.pinned[(size_t) i] != 0
        || (owner.searching && owner.matches[(size_t) i] != 0))
        return 1.0f;
    const auto rank = (float) ((((juce::uint32) i * 2654435761u) >> 16) & 0xffff) / 65536.0f;
    return juce::jlimit (0.0f, 1.0f, (lodKeep - rank) / (0.3f * lodKeep));
}

void MapPage::Canvas::rebuildCache()
{
    lodKeep = owner.numVisible > 0 ? (float) pointBudget * zoom * zoom / (float) owner.numVisible : 1.0f;

    const auto scale = juce::jmax (1.0f, (float) juce::Component::getApproximateScaleFactorForComponent (this));
    const auto w = juce::jmax (1, juce::roundToInt (getWidth() * scale)), h = juce::jmax (1, juce::roundToInt (getHeight() * scale));

    if (cache.getWidth() != w || cache.getHeight() != h)
        cache = juce::Image (juce::Image::ARGB, w, h, true);
    else
        cache.clear (cache.getBounds());

    cacheValid = true;

    if (owner.map == nullptr)
        return;

    juce::Graphics g (cache);
    g.addTransform (juce::AffineTransform::scale (scale));

    const auto& pts = owner.map->points;
    if (discOf != owner.map.get())
    {
        // Rayon réel du nuage, pour poser tout le disque sur le globe.
        discOf = owner.map.get();
        auto maxR = 0.0f;
        for (auto& pt : pts)
            if (pt.placed)
                maxR = juce::jmax (maxR, juce::Point<float> (pt.x, pt.y).getDistanceFrom ({ 0.5f, 0.5f }));
        discRadius = juce::jmax (0.05f, maxR * 1.001f);
    }
    const auto r = dotRadius();
    const auto bounds = getLocalBounds().toFloat().expanded (r * 3.0f);

    // Globe : l'arrière d'abord, très pâle (non cliquable), puis le contour de la sphère.
    if (globe)
    {
        const auto R = globeRadius();
        const auto c = getLocalBounds().toFloat().getCentre();
        g.setColour (theme::text.withAlpha (0.025f));
        g.fillEllipse (juce::Rectangle<float> (R * 2.0f, R * 2.0f).withCentre (c));
        for (int i = 0; i < (int) pts.size(); ++i)
        {
            if (! pts[(size_t) i].placed || lodFade (i) <= 0.0f || isFront (i))
                continue;
            const auto p = toScreen ({ pts[(size_t) i].x, pts[(size_t) i].y });
            g.setColour (owner.colourOf (i).withAlpha (0.07f));
            g.fillEllipse (p.x - r * 0.6f, p.y - r * 0.6f, r * 1.2f, r * 1.2f);
        }
        g.setColour (theme::text.withAlpha (0.08f));
        g.drawEllipse (juce::Rectangle<float> (R * 2.0f, R * 2.0f).withCentre (c), 1.0f);
    }
    const auto glow = juce::jmin ((float) owner.numVisible, lodKeep * (float) owner.numVisible) < 6000.0f;

    // 1. Sons masqués par les filtres : à peine visibles, pour garder la forme de la carte.
    g.setColour (theme::textDim.withAlpha (0.08f));
    for (int i = 0; i < (int) pts.size(); ++i)
    {
        if (! pts[(size_t) i].placed || owner.isVisibleSound (i) || ! isFront (i))
            continue;
        const auto p = toScreen ({ pts[(size_t) i].x, pts[(size_t) i].y });
        if (bounds.contains (p))
            g.fillEllipse (p.x - r * 0.7f, p.y - r * 0.7f, r * 1.4f, r * 1.4f);
    }

    // 2. Brume de couleur (les nuages se fondent entre eux, façon nébuleuse), halo doux, puis le point.
    pads.clear();
    {
        std::array<juce::Point<float>, Category::count> sum {};
        std::array<int, Category::count> n {};
        for (int i = 0; i < (int) pts.size(); ++i)
            if (owner.isVisibleSound (i) && pts[(size_t) i].placed)
            {
                const auto c = juce::jlimit (0, Category::count - 1, owner.categories[(size_t) i]);
                sum[(size_t) c] += { pts[(size_t) i].x, pts[(size_t) i].y };
                ++n[(size_t) c];
            }
        for (int c = 0; c < Category::count; ++c)
            if (n[(size_t) c] > 0)
                pads.push_back ({ c, sum[(size_t) c] / (float) n[(size_t) c] });
    }

    if (pts.size() < 30000)
    {
        const auto haze = juce::jmax (14.0f, r * 9.0f);
        for (int i = 0; i < (int) pts.size(); ++i)
        {
            const auto fade = lodFade (i);
            if (fade <= 0.0f || ! isFront (i))
                continue;
            const auto p = toScreen ({ pts[(size_t) i].x, pts[(size_t) i].y });
            if (! bounds.expanded (haze).contains (p))
                continue;
            g.setColour (owner.colourOf (i).withAlpha (0.022f * fade));
            g.fillEllipse (p.x - haze, p.y - haze, haze * 2.0f, haze * 2.0f);
        }
    }

    for (int pass = glow ? 0 : 1; pass < 2; ++pass)
    {
        for (int i = 0; i < (int) pts.size(); ++i)
        {
            const auto fade = lodFade (i);
            if (fade <= 0.0f || ! isFront (i))
                continue;

            const auto p = toScreen ({ pts[(size_t) i].x, pts[(size_t) i].y });
            if (! bounds.contains (p))
                continue;

            const auto dimmed = owner.searching && ! owner.matches[(size_t) i];
            const auto c = owner.colourOf (i).withMultipliedAlpha (fade);

            if (pass == 0)
            {
                g.setColour (c.withAlpha (dimmed ? 0.02f : 0.10f));
                g.fillEllipse (p.x - r * 2.4f, p.y - r * 2.4f, r * 4.8f, r * 4.8f);
            }
            else
            {
                g.setColour (c.withAlpha (dimmed ? 0.15f : 0.85f));
                g.fillEllipse (p.x - r * 0.75f, p.y - r * 0.75f, r * 1.5f, r * 1.5f);
            }
        }
    }
}

void MapPage::Canvas::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    g.setColour (theme::background.darker (0.25f));
    g.fillRoundedRectangle (area, theme::mediaRadius);

    const auto results = owner.results;

    if (results == nullptr || results->sounds.empty())
    {
        g.setColour (theme::textDim);
        g.setFont (theme::body (13.0f));
        g.drawText (juce::String::fromUTF8 ("Ajoutez un dossier dans Bibliothèque : la carte de vos sons apparaîtra ici."), area, juce::Justification::centred);
        return;
    }

    if (owner.map == nullptr)
    {
        const auto p = owner.state.getMapProgress();
        const auto centreY = area.getCentreY();
        theme::drawLedLabel (g, area.getCentreX() - 110.0f, centreY - 16.0f, theme::accent,
                             juce::String::fromUTF8 ("CALCUL DE LA CARTE…  ") + juce::String (juce::roundToInt (p * 100.0f)) + " %");
        const auto bar = juce::Rectangle<float> (area.getCentreX() - 110.0f, centreY + 4.0f, 220.0f, 2.0f);
        g.setColour (theme::accent.withAlpha (0.15f));
        g.fillRect (bar);
        g.setColour (theme::accent);
        g.fillRect (bar.withWidth (bar.getWidth() * juce::jmax (0.02f, p)));
        return;
    }

    if (! cacheValid)
        rebuildCache();

    g.setOpacity (1.0f);
    g.drawImage (cache, area, juce::RectanglePlacement::stretchToFit);

    const auto& pts = owner.map->points;
    const auto r = dotRadius();
    const auto t = now();

    // Pads nommés : un point lumineux au centre de chaque catégorie (discrets quand les pistes sont sur la carte).
    bool tracksOnMap = false;
    if (owner.kit != nullptr)
        for (auto& tr : owner.kit->get().tracks)
            tracksOnMap = tracksOnMap || owner.indexOfPath.count (tr.sample) > 0;

    for (auto& [category, padCentre] : pads)
    {
        if (depthOf (padCentre) <= 0.0f)
            continue;
        if (tracksOnMap)
        {
            const auto p = toScreen (padCentre);
            g.setFont (theme::bold (11.0f));
            g.setColour (theme::categoryColour (category).withAlpha (0.55f));
            g.drawText (Category::name (category), juce::Rectangle<float> (p.x - 70.0f, p.y - 9.0f, 140.0f, 18.0f), juce::Justification::centred, false);
            continue;
        }
        const auto p = toScreen (padCentre);
        if (! area.reduced (4.0f).contains (p))
            continue;
        const auto c = theme::categoryColour (category);
        g.setColour (c.withAlpha (0.25f));
        g.fillEllipse (p.x - 13.0f, p.y - 13.0f, 26.0f, 26.0f);
        g.setColour (c);
        g.fillEllipse (p.x - 6.0f, p.y - 6.0f, 12.0f, 12.0f);
        g.setColour (theme::text);
        g.drawEllipse (p.x - 7.0f, p.y - 7.0f, 14.0f, 14.0f, 1.8f);
        g.setFont (theme::bold (12.5f));
        g.setColour (theme::text.withAlpha (0.92f));
        g.drawText (Category::name (category), juce::Rectangle<float> (p.x + 11.0f, p.y - 9.0f, 140.0f, 18.0f), juce::Justification::centredLeft, false);
    }
    const auto reduce = owner.state.getSettings().reduceAnimations;
    const auto pointOf = [&] (int i) { return toScreen ({ pts[(size_t) i].x, pts[(size_t) i].y }); };

    // Résultats de recherche : petit anneau autour de chaque son trouvé.
    if (owner.searching)
    {
        g.setColour (theme::text.withAlpha (0.7f));
        for (int i = 0; i < (int) pts.size(); ++i)
            if (owner.isVisibleSound (i) && owner.matches[(size_t) i])
            {
                const auto p = pointOf (i);
                g.drawEllipse (p.x - r - 3.0f, p.y - r - 3.0f, (r + 3.0f) * 2.0f, (r + 3.0f) * 2.0f, 1.0f);
            }
    }

    // Sélection : traits vers les sons similaires, puis anneau lime à crans (façon réticule).
    if (juce::isPositiveAndBelow (owner.selected, (int) pts.size()) && pts[(size_t) owner.selected].placed)
    {
        const auto s = pointOf (owner.selected);
        const auto appear = reduce ? 1.0f : (float) juce::jlimit (0.0, 1.0, (t - owner.selectStart) / 0.35);

        for (auto& nb : owner.neighbours)
        {
            if (! pts[(size_t) nb.index].placed)
                continue;
            const auto p = pointOf (nb.index);
            const auto end = s + (p - s) * appear;
            g.setColour (theme::text.withAlpha (nb.index == owner.previewed ? 0.7f : 0.22f));
            g.drawLine ({ s, end }, nb.index == owner.previewed ? 1.5f : 1.0f);
            g.setColour (owner.colourOf (nb.index));
            g.fillEllipse (p.x - r - 1.0f, p.y - r - 1.0f, (r + 1.0f) * 2.0f, (r + 1.0f) * 2.0f);
            g.setColour (theme::text.withAlpha (0.6f));
            g.drawEllipse (p.x - r - 3.0f, p.y - r - 3.0f, (r + 3.0f) * 2.0f, (r + 3.0f) * 2.0f, 1.0f);
        }

        const auto ring = 18.0f + r + 8.0f * (1.0f - appear);
        const auto sc = owner.colourOf (owner.selected);
        g.setColour (sc.withAlpha (0.22f));
        g.fillEllipse (s.x - ring, s.y - ring, ring * 2.0f, ring * 2.0f);
        g.setColour (sc);
        g.fillEllipse (s.x - 6.0f, s.y - 6.0f, 12.0f, 12.0f);
        g.setColour (theme::text);
        g.drawEllipse (s.x - 7.0f, s.y - 7.0f, 14.0f, 14.0f, 1.5f);
        g.drawEllipse (s.x - ring, s.y - ring, ring * 2.0f, ring * 2.0f, 2.0f);
    }

    // Son en cours d'écoute : la LED s'allume et pulse.
    for (auto sound : { owner.playingSound })
    {
        if (! owner.isPlaying (sound) || ! juce::isPositiveAndBelow (sound, (int) pts.size()))
            continue;

        const auto p = pointOf (sound);
        const auto pulse = reduce ? 0.5f : 0.5f + 0.5f * std::sin ((float) t * 14.0f);
        const auto c = owner.colourOf (sound);
        g.setColour (c.withAlpha (0.18f + 0.2f * pulse));
        g.fillEllipse (p.x - r * 5.0f, p.y - r * 5.0f, r * 10.0f, r * 10.0f);
        g.setColour (c.brighter (0.6f));
        g.fillEllipse (p.x - r * 1.6f, p.y - r * 1.6f, r * 3.2f, r * 3.2f);
    }

    // Survol : la LED grossit et une onde se propage autour.
    if (owner.isVisibleSound (owner.hovered))
    {
        const auto p = pointOf (owner.hovered);
        const auto k = reduce ? 1.0f : (float) juce::jlimit (0.0, 1.0, (t - owner.hoverStart) / hoverSeconds);
        const auto ease = 1.0f - (1.0f - k) * (1.0f - k);
        const auto c = owner.colourOf (owner.hovered);

        g.setColour (c.withAlpha (0.25f));
        g.fillEllipse (p.x - r * 3.0f, p.y - r * 3.0f, r * 6.0f, r * 6.0f);
        g.setColour (c.brighter (0.4f));
        const auto big = r * (1.0f + 0.8f * ease);
        g.fillEllipse (p.x - big, p.y - big, big * 2.0f, big * 2.0f);

        if (k < 1.0f)
        {
            const auto wave = r + 16.0f * ease;
            g.setColour (c.withAlpha (0.8f * (1.0f - k)));
            g.drawEllipse (p.x - wave, p.y - wave, wave * 2.0f, wave * 2.0f, 1.5f);
        }

        // Étiquette du nom.
        const auto name = nameOf (*results, owner.hovered);
        g.setFont (theme::mono (11.0f));
        const auto w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), name) + 16.0f;
        auto label = juce::Rectangle<float> (p.x + 12.0f, p.y - 26.0f, w, 20.0f);
        if (label.getRight() > area.getRight() - 4.0f)
            label.setX (p.x - 12.0f - w);
        g.setColour (theme::raised.withAlpha (0.95f));
        g.fillRoundedRectangle (label, theme::smallRadius);
        g.setColour (c.withAlpha (0.6f));
        g.drawRoundedRectangle (label.reduced (0.5f), theme::smallRadius, 1.0f);
        g.setColour (theme::text);
        g.drawText (name, label, juce::Justification::centred);
    }

    // Historique : constellation qui relie les sons visités, numérotés dans l'ordre.
    if (owner.simBar.history.getToggleState() && owner.history.size() > 1)
    {
        juce::Path line;
        bool started = false;
        for (auto sound : owner.history)
        {
            if (! juce::isPositiveAndBelow (sound, (int) pts.size()) || ! pts[(size_t) sound].placed)
                continue;
            const auto p = pointOf (sound);
            if (! started) line.startNewSubPath (p); else line.lineTo (p);
            started = true;
        }
        juce::Path dashed;
        const float dashes[] = { 4.0f, 4.0f };
        juce::PathStrokeType (1.2f).createDashedStroke (dashed, line, dashes, 2);
        g.setColour (theme::text.withAlpha (0.55f));
        g.fillPath (dashed);

        for (int k = 0; k < (int) owner.history.size(); ++k)
        {
            const auto sound = owner.history[(size_t) k];
            if (! juce::isPositiveAndBelow (sound, (int) pts.size()) || ! pts[(size_t) sound].placed)
                continue;
            const auto p = pointOf (sound);
            const auto current = k == owner.historyPos;
            g.setColour (theme::background);
            g.fillEllipse (juce::Rectangle<float> (12.0f, 12.0f).withCentre (p));
            g.setColour (current ? theme::accent : theme::text.withAlpha (0.8f));
            g.drawEllipse (juce::Rectangle<float> (12.0f, 12.0f).withCentre (p), 1.5f);
            g.setFont (theme::mono (10.0f));
            g.drawText (juce::String (k + 1), juce::Rectangle<float> (p.x + 6.0f, p.y - 18.0f, 24.0f, 12.0f), juce::Justification::centredLeft);
        }
    }

    // Pistes du séquenceur : points nommés, à la couleur de la piste.
    if (owner.kit != nullptr)
    {
        for (auto& t : owner.kit->get().tracks)
        {
            const auto it = owner.indexOfPath.find (t.sample);
            if (it == owner.indexOfPath.end() || ! pts[(size_t) it->second].placed || ! isFront (it->second))
                continue;
            const auto p = pointOf (it->second);
            if (! area.reduced (4.0f).contains (p))
                continue;
            const auto c = theme::categoryColour (t.category);
            g.setColour (c.withAlpha (0.25f));
            g.fillEllipse (p.x - 12.0f, p.y - 12.0f, 24.0f, 24.0f);
            g.setColour (c);
            g.fillEllipse (p.x - 5.5f, p.y - 5.5f, 11.0f, 11.0f);
            g.setColour (theme::text);
            g.drawEllipse (p.x - 7.0f, p.y - 7.0f, 14.0f, 14.0f, 1.8f);
            g.setFont (theme::bold (12.5f));
            g.drawText (t.name, juce::Rectangle<float> (p.x + 11.0f, p.y - 9.0f, 140.0f, 18.0f), juce::Justification::centredLeft, false);
        }
    }
}

void MapPage::Canvas::setHovered (int sound)
{
    if (sound == owner.hovered)
        return;

    owner.hovered = sound;
    owner.hoverStart = now();

    // Petit son d'interface : pas plus d'un tous les 45 ms, hauteur selon la position du point.
    if (sound >= 0 && owner.state.getSettings().uiSounds && owner.hoverStart - lastTick > 0.045)
    {
        lastTick = owner.hoverStart;
        owner.state.getPlayer().tick (1.0f - owner.map->points[(size_t) sound].y);
    }

    setMouseCursor (sound >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    repaint();
}

void MapPage::Canvas::mouseMove (const juce::MouseEvent& e)
{
    setHovered (soundAt (e.position));
}

void MapPage::Canvas::mouseExit (const juce::MouseEvent&)
{
    setHovered (-1);
}

void MapPage::Canvas::mouseDown (const juce::MouseEvent& e)
{
    // Clic droit : navigation seulement (déplacer la carte ou tourner le globe), les points sont ignorés.
    navigating = e.mods.isPopupMenu();
    downSound = navigating ? -1 : soundAt (e.position);
    dragStartCentre = centre;
    dragYaw = yaw;
    dragPitch = pitch;
    dragging = draggedOut = false;
}

void MapPage::Canvas::mouseDrag (const juce::MouseEvent& e)
{
    if (e.getDistanceFromDragStart() < 5 || draggedOut)
        return;

    // Glisser depuis un point : le fichier part vers Ableton. Depuis le vide : on déplace la carte.
    if (downSound >= 0 && ! dragging)
    {
        draggedOut = true;
        owner.dragOut (downSound, this);
        return;
    }

    dragging = true;
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    if (globe)
    {
        const auto k = 1.0f / juce::jmax (1.0f, globeRadius());
        yaw = dragYaw + (float) e.getDistanceFromDragStartX() * k;
        pitch = juce::jlimit (-1.45f, 1.45f, dragPitch - (float) e.getDistanceFromDragStartY() * k);
        invalidate();
        return;
    }
    const auto side = juce::jmax (1.0f, (float) juce::jmin (getWidth(), getHeight()) * baseScale);
    centre = dragStartCentre - e.getOffsetFromDragStart().toFloat() / (side * zoom);
    invalidate();
}

void MapPage::Canvas::mouseUp (const juce::MouseEvent& e)
{
    if (dragging)
        setMouseCursor (juce::MouseCursor::NormalCursor);

    if (! navigating && ! dragging && ! draggedOut && downSound >= 0 && e.getDistanceFromDragStart() < 5)
        owner.select (downSound, true);

    dragging = draggedOut = navigating = false;
    downSound = -1;
}

void MapPage::Canvas::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (soundAt (e.position) < 0)
        resetView();
}

void MapPage::Canvas::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const auto delta = std::abs (w.deltaY) > std::abs (w.deltaX) ? w.deltaY : w.deltaX;
    zoomBy (std::pow (2.0f, delta * 1.5f), e.position);
}

//==============================================================================
// Liste des sons similaires

int MapPage::SimilarList::rowAt (int y) const
{
    const auto row = y / rowHeight;
    return juce::isPositiveAndBelow (row, (int) owner.neighbours.size()) ? row : -1;
}

void MapPage::SimilarList::paint (juce::Graphics& g)
{
    if (owner.results == nullptr)
        return;

    for (int row = 0; row < (int) owner.neighbours.size(); ++row)
    {
        const auto& nb = owner.neighbours[(size_t) row];
        auto r = juce::Rectangle<float> (0.0f, (float) (row * rowHeight), (float) getWidth(), (float) rowHeight - 4.0f);
        const auto playing = owner.isPlaying (nb.index);
        const auto active = row == hoverRow || nb.index == owner.previewed;

        if (active)
        {
            g.setColour (theme::raised);
            g.fillRoundedRectangle (r, theme::smallRadius);
        }

        theme::drawLed (g, { r.getX() + 10.0f, r.getCentreY() }, owner.colourOf (nb.index), true, 8.0f);

        auto text = r.withTrimmedLeft (26.0f).withTrimmedRight (6.0f);
        g.setFont (theme::mono (11.5f));
        g.setColour (playing ? theme::accent : theme::textDim);
        g.drawText (juce::String (juce::roundToInt (nb.percent)) + " %", text.removeFromRight (40.0f), juce::Justification::centredRight);

        // Petite barre de ressemblance.
        auto barArea = text.removeFromRight (juce::jmin (90.0f, text.getWidth() * 0.4f)).withSizeKeepingCentre (juce::jmin (90.0f, text.getWidth() * 0.4f), 4.0f);
        g.setColour (theme::raised.brighter (0.1f));
        g.fillRoundedRectangle (barArea, 2.0f);
        const auto filled = barArea.withWidth (barArea.getWidth() * juce::jlimit (0.0f, 1.0f, nb.percent / 100.0f));
        g.setGradientFill (juce::ColourGradient (theme::accent, filled.getX(), 0.0f, theme::green, filled.getRight(), 0.0f, false));
        g.fillRoundedRectangle (filled, 2.0f);
        text.removeFromRight (10.0f);

        g.setFont (theme::body (12.5f));
        g.setColour (playing ? theme::accent : theme::text);
        g.drawFittedText (nameOf (*owner.results, nb.index), text.toNearestInt(), juce::Justification::centredLeft, 1);
    }
}

void MapPage::SimilarList::mouseMove (const juce::MouseEvent& e)
{
    const auto row = rowAt (e.y);
    if (row != hoverRow)
    {
        hoverRow = row;
        setTooltip (row >= 0 ? juce::String::fromUTF8 ("Clic : écouter · double-clic : voir ses voisins · glisser : vers Ableton") : juce::String());
        repaint();
    }
}

void MapPage::SimilarList::mouseExit (const juce::MouseEvent&)
{
    hoverRow = -1;
    repaint();
}

void MapPage::SimilarList::mouseDown (const juce::MouseEvent& e)
{
    downRow = rowAt (e.y);
    draggedOut = false;
}

void MapPage::SimilarList::mouseDrag (const juce::MouseEvent& e)
{
    if (downRow >= 0 && ! draggedOut && e.getDistanceFromDragStart() > 5)
    {
        draggedOut = true;
        owner.dragOut (owner.neighbours[(size_t) downRow].index, this);
    }
}

void MapPage::SimilarList::mouseUp (const juce::MouseEvent& e)
{
    if (! draggedOut && downRow >= 0 && downRow == rowAt (e.y) && e.getNumberOfClicks() == 1)
    {
        const auto sound = owner.neighbours[(size_t) downRow].index;
        owner.previewed = sound;
        owner.playSound (sound);
        owner.canvas.repaint();
        repaint();
    }

    downRow = -1;
}

void MapPage::SimilarList::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto row = rowAt (e.y);
    if (row >= 0)
        owner.focusSound (owner.neighbours[(size_t) row].index);
}

//==============================================================================
// Barre de similarité

MapPage::SimilarityBar::SimilarityBar (MapPage& o) : owner (o)
{
    history.label = "Historique";
    history.setClickingTogglesState (true);
    history.setTooltip (juce::String::fromUTF8 ("Historique : relie les sons visités ; ◀ ▶ pour revenir en arrière dans l'ordre"));
    history.onClick = [this] { owner.canvas.repaint(); repaint(); };

    heart.activeColour = theme::red;
    heart.setTooltip (juce::String::fromUTF8 ("Ajouter le son aux favoris (ou le retirer)"));
    heart.onClick = [this]
    {
        if (owner.results == nullptr || ! juce::isPositiveAndBelow (owner.selected, (int) owner.results->sounds.size()))
            return;
        const auto& path = owner.results->sounds[(size_t) owner.selected].path;
        owner.state.setFavourite (path, ! owner.state.isFavourite (path));
        owner.updateSelectionButtons();
    };

    folder.setTooltip (juce::String::fromUTF8 ("Montrer le fichier dans l'Explorateur / le Finder"));
    folder.onClick = [this]
    {
        if (owner.results != nullptr && juce::isPositiveAndBelow (owner.selected, (int) owner.results->sounds.size()))
            owner.results->sounds[(size_t) owner.selected].getFile().revealToUser();
    };

    for (auto* b : { &history, &heart, &folder })
        addAndMakeVisible (b);
}

void MapPage::SimilarityBar::resized()
{
    auto r = getLocalBounds().reduced (12, 9);
    folder.setBounds (r.removeFromRight (36));
    r.removeFromRight (8);
    heart.setBounds (r.removeFromRight (36));
    r.removeFromRight (8);
    history.setBounds (r.removeFromRight (132));
}

juce::Rectangle<float> MapPage::SimilarityBar::leftArrow() const
{
    return { 104.0f, (float) getHeight() / 2.0f - 15.0f, 30.0f, 30.0f };
}

juce::Rectangle<float> MapPage::SimilarityBar::rightArrow() const
{
    return { (float) history.getX() - 30.0f - 26.0f, (float) getHeight() / 2.0f - 15.0f, 30.0f, 30.0f };
}

juce::Rectangle<float> MapPage::SimilarityBar::dotsArea() const
{
    return juce::Rectangle<float>::leftTopRightBottom (leftArrow().getRight() + 18.0f, 0.0f, rightArrow().getX() - 18.0f, (float) getHeight());
}

juce::Point<float> MapPage::SimilarityBar::dotCentre (int k) const
{
    const auto area = dotsArea();
    const auto n = (int) owner.neighbours.size();
    const auto step = n > 1 ? area.getWidth() / (float) (n - 1) : 0.0f;
    return { area.getX() + step * (float) k, area.getCentreY() };
}

int MapPage::SimilarityBar::dotAt (juce::Point<float> p) const
{
    for (int k = 0; k < (int) owner.neighbours.size(); ++k)
        if (dotCentre (k).getDistanceFrom (p) < 11.0f)
            return k;
    return -1;
}

void MapPage::SimilarityBar::paint (juce::Graphics& g)
{
    auto bar = getLocalBounds().toFloat();
    g.setColour (theme::panel.withAlpha (0.94f));
    g.fillRoundedRectangle (bar, 14.0f);
    g.setColour (theme::text.withAlpha (0.07f));
    g.drawRoundedRectangle (bar.reduced (0.5f), 14.0f, 1.0f);

    g.setFont (theme::body (13.0f));
    g.setColour (theme::textDim);
    g.drawText (juce::String::fromUTF8 ("Similarité"), juce::Rectangle<float> (20.0f, 0.0f, 84.0f, bar.getHeight()), juce::Justification::centredLeft);

    const auto& nbs = owner.neighbours;
    const auto historyMode = history.getToggleState();
    const auto canStep = historyMode ? owner.history.size() > 1 : ! nbs.empty();
    for (auto [r, icon] : { std::pair { leftArrow(), 20 }, std::pair { rightArrow(), 21 } })
    {
        g.setColour (theme::raised);
        g.fillEllipse (r);
        theme::drawIcon (g, icon, r.withSizeKeepingCentre (14.0f, 14.0f), canStep ? theme::text : theme::textFaint);
    }

    const auto area = dotsArea();
    if (historyMode)
    {
        g.setColour (theme::textDim);
        g.drawText (owner.history.empty() ? juce::String::fromUTF8 ("Aucun son visité")
                                          : juce::String::fromUTF8 ("Historique : son ") + juce::String (owner.historyPos + 1) + " / " + juce::String ((int) owner.history.size()),
                    area, juce::Justification::centred);
        return;
    }

    if (nbs.empty())
    {
        g.setColour (theme::textFaint);
        g.drawText (juce::String::fromUTF8 ("Choisissez un son sur la carte"), area, juce::Justification::centred);
        return;
    }

    g.setColour (theme::text.withAlpha (0.08f));
    g.fillRect (area.getX(), area.getCentreY() - 0.5f, area.getWidth(), 1.0f);
    for (int k = 0; k < (int) nbs.size(); ++k)
    {
        const auto c = dotCentre (k);
        const auto active = nbs[(size_t) k].index == owner.previewed || owner.isPlaying (nbs[(size_t) k].index);
        const auto size = active ? 16.0f : (k == hoverDot ? 12.0f : 5.0f + 6.0f * juce::jlimit (0.0f, 1.0f, nbs[(size_t) k].percent / 100.0f));
        if (active)
        {
            g.setColour (owner.colourOf (nbs[(size_t) k].index).withAlpha (0.35f));
            g.fillEllipse (juce::Rectangle<float> (size + 8.0f, size + 8.0f).withCentre (c));
        }
        g.setColour (active ? theme::text : owner.colourOf (nbs[(size_t) k].index).withAlpha (0.9f));
        g.fillEllipse (juce::Rectangle<float> (size, size).withCentre (c));
    }
}

void MapPage::SimilarityBar::mouseMove (const juce::MouseEvent& e)
{
    const auto d = dotAt (e.position);
    if (d != hoverDot)
    {
        hoverDot = d;
        setTooltip (d >= 0 && owner.results != nullptr
                    ? owner.results->sounds[(size_t) owner.neighbours[(size_t) d].index].getName() + "  ·  "
                      + juce::String (juce::roundToInt (owner.neighbours[(size_t) d].percent)) + " %  (clic : ouvrir ce son)"
                    : juce::String());
        setMouseCursor (d >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void MapPage::SimilarityBar::mouseExit (const juce::MouseEvent&)
{
    hoverDot = -1;
    repaint();
}

void MapPage::SimilarityBar::mouseDown (const juce::MouseEvent& e)
{
    if (leftArrow().expanded (4.0f).contains (e.position))   { owner.stepSimilar (-1); return; }
    if (rightArrow().expanded (4.0f).contains (e.position))  { owner.stepSimilar (1); return; }

    // Clic sur un point : ce son devient le son choisi (écoute, voisins, centrage).
    const auto d = dotAt (e.position);
    if (d >= 0 && ! history.getToggleState())
    {
        const auto sound = owner.neighbours[(size_t) d].index;
        owner.select (sound, true);
        if (owner.map != nullptr && owner.map->points[(size_t) sound].placed)
            owner.canvas.centreOn ({ owner.map->points[(size_t) sound].x, owner.map->points[(size_t) sound].y }, owner.canvas.getZoom());
    }
}
