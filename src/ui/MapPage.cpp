#include "MapPage.h"

using namespace dko;

namespace
{
    constexpr int playIdBase   = 700000;
    constexpr int sideWidth    = 150;     // 3.2.1 : volet réduit de moitié, seulement les sons similaires
    constexpr int chipHeight   = 24;
    constexpr int minChipWidth = 104;
    constexpr int numSimilar   = 10;
    constexpr float maxZoom    = 40.0f;
    constexpr float minZoom    = 0.45f;   // 3.2.1 : on peut dézoomer au-delà de la carte entière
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

void MapPage::Chip::clicked (const juce::ModifierKeys& mods)
{
    // Aucune choisie : tout est affiché. Clic gauche : choisir / enlever ; clic droit : seulement enlever.
    auto& picked = owner.pickedCategories[(size_t) category];
    picked = mods.isPopupMenu() ? false : ! picked;
    owner.updateFilters();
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
        auto* chip = chips.add (new Chip (*this, c));   // clic gauche / droit : voir Chip::clicked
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
    // Échap : efface et quitte la recherche ; Entrée : garde la recherche et rend la main à la carte.
    search.onEscapeKey = [this] { search.clear(); updateFilters(); leaveSearch(); };
    search.onReturnKey = [this] { leaveSearch(); };
    search.setIndents (14, 0);
    search.setJustification (juce::Justification::centredLeft);
    addAndMakeVisible (search);

    onlyLibrary.setTooltip (juce::String::fromUTF8 ("N'affiche que les sons gardés pour la bibliothèque propre (sans les doublons écartés)"));
    onlyLibrary.onClick = [this] { updateFilters(); };
    addAndMakeVisible (onlyLibrary);

    sortButton.setTooltip (juce::String::fromUTF8 ("Ouvre la page Tri sur la catégorie de ce son, pour la corriger si besoin"));

    zoomIn.setTooltip ("Zoomer (ou molette)");
    zoomOut.setTooltip (juce::String::fromUTF8 ("Dézoomer (ou molette)"));
    zoomFit.setTooltip (juce::String::fromUTF8 ("Revenir à la carte entière (ou double-clic dans le vide)"));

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

    // Disque / Globe : un seul interrupteur à glissière (la pastille glisse d'un côté à l'autre).
    viewSwitch.onChange = [this] (bool globeOn) { canvas.setGlobe (globeOn); };
    addAndMakeVisible (viewSwitch);

    addAndMakeVisible (canvas);
    addAndMakeVisible (similar);
    addAndMakeVisible (zoomIn);
    addAndMakeVisible (zoomOut);
    addAndMakeVisible (zoomFit);
    addAndMakeVisible (simBar);

    state.addChangeListener (this);
    addMouseListener (this, true);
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
    const auto sound = current();   // 3.3.1 : le son écouté dans la liste ou la barre, sinon le son choisi
    if (kit == nullptr || results == nullptr || ! juce::isPositiveAndBelow (sound, (int) results->sounds.size())
        || ! juce::isPositiveAndBelow (track, (int) kit->get().tracks.size()))
        return;

    const auto path = results->sounds[(size_t) sound].path;
    const auto category = categories[(size_t) sound];
    kit->edit ([track, path, category] (dko::Kit& k)
    {
        k.tracks[(size_t) track].sample = path;
        k.tracks[(size_t) track].category = category;
    });
    kit->selectTrack (track);
    if (onAssigned)
        onAssigned (track);
}

std::pair<juce::String, int> MapPage::currentSound() const
{
    const auto sound = current();
    if (results == nullptr || ! juce::isPositiveAndBelow (sound, (int) results->sounds.size()))
        return {};
    return { results->sounds[(size_t) sound].path, categories[(size_t) sound] };
}

void MapPage::layerOnTrack (int track)
{
    const auto [path, category] = currentSound();
    if (kit == nullptr || path.isEmpty() || ! juce::isPositiveAndBelow (track, (int) kit->get().tracks.size()))
        return;
    kit->edit ([track, path = path, category = category] (dko::Kit& k)
    {
        auto& t = k.tracks[(size_t) track];
        if (t.sample.isEmpty())
        {
            t.sample = path;
            t.category = category;
        }
        else if ((int) t.layers.size() < dko::Track::maxLayers)
        {
            dko::Track::Layer l;
            l.sample = path;
            l.category = category;
            t.layers.push_back (l);
        }
    });
    kit->selectTrack (track);
    if (onAssigned)
        onAssigned (track);
}

void MapPage::leaveSearch()
{
    // Le clavier revient à la fenêtre principale : flèches (similarité), Espace, raccourcis.
    if (! search.hasKeyboardFocus (true))
        return;
    for (auto* p = getParentComponent(); p != nullptr; p = p->getParentComponent())
        if (p->getWantsKeyboardFocus())
        {
            p->grabKeyboardFocus();
            return;
        }
    search.giveAwayKeyboardFocus();
}

void MapPage::mouseDown (const juce::MouseEvent& e)
{
    // Un clic n'importe où ailleurs que dans la barre de recherche la quitte.
    if (e.eventComponent != &search)
        leaveSearch();

    // Onglets du volet de droite : Similaires / Présélection.
    if (e.eventComponent == this)
    {
        const auto p = e.getPosition();
        if (similarTab.contains (p) || shortlistTab.contains (p))
        {
            showShortlist = shortlistTab.contains (p);
            similar.repaint();
            repaint (side);
        }
    }
}

bool MapPage::deselect()
{
    if (selected < 0 && previewed < 0)
        return false;
    selected = previewed = -1;
    neighbours.clear();
    if (playingSound >= 0 && isPlaying (playingSound))
        state.stop();
    playingSound = -1;
    updateSelectionButtons();
    canvas.repaint();
    similar.repaint();
    repaint();
    return true;
}

void MapPage::preview (int sound)
{
    if (results == nullptr || ! juce::isPositiveAndBelow (sound, (int) results->sounds.size()))
        return;
    if (selected < 0)
    {
        select (sound, true);
        return;
    }
    previewed = sound == selected ? -1 : sound;
    selectStart = now();
    playSound (sound);
    // Le cercle de la carte suit le son écouté ; s'il est hors de l'écran, la carte s'y déplace.
    if (map != nullptr && map->points[(size_t) sound].placed)
    {
        const auto p = canvas.toScreen ({ map->points[(size_t) sound].x, map->points[(size_t) sound].y });
        if (! canvas.getLocalBounds().toFloat().reduced (30.0f).contains (p) || ! canvas.isFront (sound))
            canvas.centreOn ({ map->points[(size_t) sound].x, map->points[(size_t) sound].y }, canvas.getZoom());
    }
    // Échange à chaud : le son écouté remplace celui de la piste.
    if (kit != nullptr && juce::isPositiveAndBelow (hotSwapTrack, (int) kit->get().tracks.size())
        && kit->get().tracks[(size_t) hotSwapTrack].sample != results->sounds[(size_t) sound].path)
        assignToTrack (hotSwapTrack);
    updateSelectionButtons();
    canvas.repaint();
    similar.repaint();
    simBar.repaint();
}

std::vector<MapPage::ListRow> MapPage::listRows() const
{
    std::vector<ListRow> rows;
    if (showShortlist)
    {
        for (auto& path : state.getSettings().shortlist)
            if (const auto it = indexOfPath.find (path); it != indexOfPath.end())
                rows.push_back ({ it->second, -1.0f });
        return rows;
    }
    for (auto& nb : neighbours)
        rows.push_back ({ nb.index, nb.percent });
    return rows;
}

bool MapPage::keyPressed (const juce::KeyPress& key)
{
    if (key.getKeyCode() == juce::KeyPress::escapeKey)  return deselect();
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
    preview (neighbours[(size_t) k].index);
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
    {
        c->setButtonText (Category::name (c->category));
        c->setVisible (Category::isUsed (c->category));
        c->repaint();
    }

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
    const auto sound = current();
    const auto has = results != nullptr && juce::isPositiveAndBelow (sound, (int) results->sounds.size());
    const auto fav = has && state.isFavourite (results->sounds[(size_t) sound].path);
    const auto pinned = has && state.isShortlisted (results->sounds[(size_t) sound].path);
    simBar.heart.setEnabled (has);
    simBar.folder.setEnabled (has);
    simBar.pin.setEnabled (has);
    simBar.heart.setToggleState (fav, juce::dontSendNotification);
    simBar.heart.icon = fav ? 11 : 10;
    simBar.heart.repaint();
    simBar.pin.setToggleState (pinned, juce::dontSendNotification);
    simBar.pin.icon = pinned ? 29 : 28;
    simBar.pin.repaint();
    if (onSelectionColour)
        onSelectionColour (has ? colourOf (sound) : juce::Colours::transparentBlack);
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
    if (canvas.isIntroRunning())
        canvas.repaint();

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
    int used = 0;
    for (int c = 0; c < Category::count; ++c)
        used += Category::isUsed (c) ? 1 : 0;
    const auto chipsWidth = r.getWidth() - 40 - 54 - 104;
    const auto perRow = chipsWidth / (minChipWidth + 5) >= used ? used : (used + 1) / 2;
    const auto chipWidth = juce::jmin (130, (chipsWidth - 5 * (perRow - 1)) / perRow);
    const auto chipRows = (used + perRow - 1) / perRow;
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
    for (int i = 0, slot = 0; i < chips.size(); ++i)
        if (Category::isUsed (i))
        {
            chips[i]->setBounds (f.getX() + 54 + (slot % perRow) * (chipWidth + 5), f.getY() + (slot / perRow) * (chipHeight + 5), chipWidth, chipHeight);
            ++slot;
        }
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
    viewSwitch.setBounds (canvas.getRight() - 12 - 128, canvas.getY() + 12, 128, 22);
    viewSwitch.toFront (false);

    // Similarité : en bas de la carte, séparée du zoom.
    simBar.setBounds (canvas.getBounds().reduced (20, 16).removeFromBottom (54).withTrimmedRight (52));

    auto s = side.reduced (12, 18);
    info = {};
    similarHeader = s.removeFromTop (28);
    {
        auto tabs = similarHeader;
        similarTab = tabs.removeFromLeft (tabs.getWidth() / 2);
        shortlistTab = tabs;
    }
    similar.setBounds (s);
}

void MapPage::paint (juce::Graphics& g)
{
    g.fillAll (theme::background);

    g.setColour (theme::border);
    g.fillRect (filterBar.getX(), filterBar.getBottom() - 1, filterBar.getWidth(), 1);

    // Panneau de droite : posé sur le fond, séparé par une fine ligne.
    theme::drawLine (g, side.toFloat(), true);

    // Volet de droite : deux onglets, les sons similaires ou la présélection.
    {
        const auto count = (int) listRows().size();
        const auto n = showShortlist ? count : (int) state.getSettings().shortlist.size();
        for (auto [r, text, on] : { std::tuple { similarTab, juce::String::fromUTF8 ("SIMILAIRES"), ! showShortlist },
                                    std::tuple { shortlistTab, juce::String::fromUTF8 ("PRÉSÉL. ") + juce::String (n), showShortlist } })
        {
            g.setFont (theme::label());
            g.setColour (on ? theme::text : theme::textFaint);
            g.drawText (text, r.withTrimmedBottom (4), juce::Justification::centredLeft, true);
            if (on)
            {
                g.setColour (theme::accent);
                g.fillRect (r.getX(), r.getBottom() - 3, juce::jmin (r.getWidth() - 6, 56), 2);
            }
        }
    }
    if (showShortlist)
    {
        if (listRows().empty())
        {
            g.setColour (theme::textFaint);
            g.setFont (theme::body (11.5f));
            g.drawFittedText (juce::String::fromUTF8 ("Aucun son présélectionné. Choisissez un son, puis le marque-page de la barre du bas."),
                              similarHeader.translated (0, 28).withHeight (80), juce::Justification::topLeft, 5, 1.0f);
        }
    }
    else if (selected < 0 || results == nullptr)
    {
        g.setColour (theme::textFaint);
        g.setFont (theme::body (11.5f));
        g.drawFittedText (juce::String::fromUTF8 ("Cliquez un point pour voir les sons qui lui ressemblent."),
                          similarHeader.translated (0, 28).withHeight (60), juce::Justification::topLeft, 4, 1.0f);
    }
    else if (neighbours.empty())
    {
        g.setColour (theme::textDim);
        g.setFont (theme::body (11.5f));
        g.drawText (juce::String::fromUTF8 ("Aucun son comparable."), similarHeader.translated (0, 28), juce::Justification::centredLeft);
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
    // 3.3.1 : arrivée sur le globe, façon Google Earth mais très douce (environ une seconde).
    introStart = on && ! owner.state.getSettings().reduceAnimations ? now() : -1.0;
    invalidate();
}

bool MapPage::Canvas::isIntroRunning() const
{
    return globe && introStart > 0.0 && now() - introStart < 1.05;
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
    introStart = -1.0;
    zoom = juce::jlimit (minZoom, maxZoom, juce::jmax (zoom, newZoom));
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
    introStart = -1.0;
    if (globe)
    {
        zoom = juce::jlimit (minZoom, 6.0f, zoom * factor);
        invalidate();
        return;
    }
    const auto before = toMap (around);
    zoom = juce::jlimit (minZoom, maxZoom, zoom * factor);
    const auto after = toMap (around);
    centre += before - after;

    if (zoom <= 1.0f)
        centre = { 0.5f, 0.5f };    // carte entière ou plus loin : toujours centrée

    invalidate();
}

int MapPage::Canvas::soundAt (juce::Point<float> screen) const
{
    if (owner.map == nullptr)
        return -1;

    const auto& pts = owner.map->points;
    const auto reach = juce::jmax (8.0f, dotRadius() + 4.0f);
    // Recherche en cours : seuls les sons trouvés répondent, et le plus proche est choisi où qu'il soit.
    const auto searching = owner.searching;
    auto best = searching ? std::numeric_limits<float>::max() : reach * reach;
    int found = -1;

    for (int i = 0; i < (int) pts.size(); ++i)
    {
        if (lodFade (i) <= 0.0f || ! isFront (i))
            continue;
        if (searching && owner.matches[(size_t) i] == 0)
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

int MapPage::Canvas::nearestSound (juce::Point<float> screen) const
{
    // Clic dans le vide : le son le plus proche parmi ceux qui passent les filtres (et la recherche).
    if (owner.map == nullptr)
        return -1;
    const auto& pts = owner.map->points;
    auto best = std::numeric_limits<float>::max();
    int found = -1;
    for (int i = 0; i < (int) pts.size(); ++i)
    {
        if (lodFade (i) <= 0.0f || ! isFront (i) || ! pts[(size_t) i].placed)
            continue;
        if (owner.searching && owner.matches[(size_t) i] == 0)
            continue;
        const auto d = toScreen ({ pts[(size_t) i].x, pts[(size_t) i].y }).getDistanceSquaredFrom (screen);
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
    lodKeep = owner.numVisible > 0 ? (float) pointBudget * juce::jmax (1.0f, zoom * zoom) / (float) owner.numVisible : 1.0f;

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
        const auto haze = juce::jlimit (8.0f, 20.0f, r * 6.0f);   // brume : même aspect avec peu ou beaucoup de points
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
                // Halo fin, proportionnel au point (3.2.1 : n'épaissit plus quand il y a peu de sons).
                const auto halo = juce::jmin (r * 1.7f, r + 3.0f);
                g.setColour (c.withAlpha (dimmed ? 0.02f : 0.12f));
                g.fillEllipse (p.x - halo, p.y - halo, halo * 2.0f, halo * 2.0f);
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

    if (isIntroRunning())
    {
        // Zoom de 0,82 à 1 et petite rotation qui ralentit (courbe douce), puis plus rien.
        const auto k = (float) juce::jlimit (0.0, 1.0, (now() - introStart) / 1.0);
        const auto ease = 1.0f - std::pow (1.0f - k, 3.0f);
        zoom = 0.82f + 0.18f * ease;
        yaw = -0.55f * (1.0f - ease);
        pitch = 0.18f * (1.0f - ease);
        cacheValid = false;
        if (k >= 1.0f)
        {
            zoom = 1.0f;
            yaw = pitch = 0.0f;
            introStart = -1.0;
        }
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
            continue;                 // 3.2.1 : plus de noms de catégories écrits sur la carte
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
    }
    const auto reduce = owner.state.getSettings().reduceAnimations;
    const auto pointOf = [&] (int i) { return toScreen ({ pts[(size_t) i].x, pts[(size_t) i].y }); };

    // Résultats de recherche (3.3.1) : plus d'anneau blanc ; les sons trouvés ressortent par leur
    // propre couleur (lueur et point plus gros), les autres restent éteints.
    if (owner.searching)
    {
        const auto big = juce::jmax (r * 1.5f, 3.5f);
        for (int i = 0; i < (int) pts.size(); ++i)
            if (owner.isVisibleSound (i) && owner.matches[(size_t) i] && isFront (i))
            {
                const auto p = pointOf (i);
                const auto c = owner.colourOf (i);
                g.setColour (c.withAlpha (0.28f));
                g.fillEllipse (juce::Rectangle<float> (big * 4.0f, big * 4.0f).withCentre (p));
                g.setColour (c.brighter (0.25f));
                g.fillEllipse (juce::Rectangle<float> (big * 2.0f, big * 2.0f).withCentre (p));
            }
    }

    // Sélection : traits du son de départ vers les sons similaires, puis grand anneau sur le son
    // écouté (3.3.1 : il suit la liste et la barre du bas) ; le son de départ garde un petit repère.
    if (juce::isPositiveAndBelow (owner.selected, (int) pts.size()) && pts[(size_t) owner.selected].placed)
    {
        const auto s = pointOf (owner.selected);
        const auto cur = juce::isPositiveAndBelow (owner.current(), (int) pts.size()) && pts[(size_t) owner.current()].placed
                             ? owner.current() : owner.selected;
        const auto sCur = pointOf (cur);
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

        if (cur != owner.selected)
        {
            // Son de départ : petit repère (point plein et anneau fin).
            const auto oc = owner.colourOf (owner.selected);
            g.setColour (oc);
            g.fillEllipse (s.x - 5.0f, s.y - 5.0f, 10.0f, 10.0f);
            g.setColour (theme::text.withAlpha (0.75f));
            g.drawEllipse (s.x - 9.0f, s.y - 9.0f, 18.0f, 18.0f, 1.2f);
        }

        const auto ring = 18.0f + r + 8.0f * (1.0f - appear);
        const auto sc = owner.colourOf (cur);
        g.setColour (sc.withAlpha (0.22f));
        g.fillEllipse (sCur.x - ring, sCur.y - ring, ring * 2.0f, ring * 2.0f);
        g.setColour (sc);
        g.fillEllipse (sCur.x - 6.0f, sCur.y - 6.0f, 12.0f, 12.0f);
        g.setColour (theme::text);
        g.drawEllipse (sCur.x - 7.0f, sCur.y - 7.0f, 14.0f, 14.0f, 1.5f);
        g.drawEllipse (sCur.x - ring, sCur.y - ring, ring * 2.0f, ring * 2.0f, 2.0f);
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
        }
    }

    // Son choisi : son nom, en petit, en haut au milieu de la carte (même ligne que Disque / Globe).
    if (juce::isPositiveAndBelow (owner.selected, (int) results->sounds.size()))
    {
        // 3.3.1 : écrit plus gros.
        const auto sound = owner.current();
        const auto name = nameOf (*results, sound);
        g.setFont (theme::bold (16.0f));
        const auto w = juce::jmin (area.getWidth() * 0.55f, juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), name) + 44.0f);
        const auto label = juce::Rectangle<float> (area.getCentreX() - w * 0.5f, 10.0f, w, 30.0f);
        g.setColour (theme::raised.withAlpha (0.88f));
        g.fillRoundedRectangle (label, 15.0f);
        theme::drawLed (g, { label.getX() + 16.0f, label.getCentreY() }, owner.colourOf (sound), true, 9.0f);
        g.setColour (theme::text);
        g.drawText (name, label.withTrimmedLeft (28.0f).withTrimmedRight (12.0f), juce::Justification::centred, true);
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

    introStart = -1.0;   // un geste arrête l'arrivée sur le globe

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

    // 3.3.1 : clic dans le vide (entre les points) : le son le plus proche du clic.
    if (! navigating && ! dragging && ! draggedOut && downSound < 0 && e.getDistanceFromDragStart() < 5 && e.getNumberOfClicks() == 1)
        downSound = nearestSound (e.position);

    if (! navigating && ! dragging && ! draggedOut && downSound >= 0 && e.getDistanceFromDragStart() < 5)
    {
        owner.select (downSound, true);
        // Recherche : le son trouvé le plus proche peut être loin du clic ; la carte s'y déplace.
        const auto p = toScreen ({ owner.map->points[(size_t) downSound].x, owner.map->points[(size_t) downSound].y });
        if (! getLocalBounds().toFloat().reduced (20.0f).contains (p))
            centreOn ({ owner.map->points[(size_t) downSound].x, owner.map->points[(size_t) downSound].y }, zoom);
    }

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
    return juce::isPositiveAndBelow (row, (int) owner.listRows().size()) ? row : -1;
}

void MapPage::SimilarList::paint (juce::Graphics& g)
{
    if (owner.results == nullptr)
        return;

    const auto rows = owner.listRows();
    for (int row = 0; row < (int) rows.size() && row * rowHeight < getHeight(); ++row)
    {
        const auto& item = rows[(size_t) row];
        auto r = juce::Rectangle<float> (0.0f, (float) (row * rowHeight), (float) getWidth(), (float) rowHeight - 4.0f);
        const auto playing = owner.isPlaying (item.sound);
        const auto active = row == hoverRow || item.sound == owner.current();

        if (active)
        {
            g.setColour (theme::raised);
            g.fillRoundedRectangle (r, theme::smallRadius);
        }

        theme::drawLed (g, { r.getX() + 10.0f, r.getCentreY() }, owner.colourOf (item.sound), true, 8.0f);

        auto text = r.withTrimmedLeft (22.0f).withTrimmedRight (4.0f);
        if (item.percent >= 0.0f)
        {
            g.setFont (theme::mono (11.0f));
            g.setColour (playing ? theme::accent : theme::textDim);
            g.drawText (juce::String (juce::roundToInt (item.percent)) + " %", text.removeFromRight (36.0f), juce::Justification::centredRight);
        }
        else
        {
            // Présélection : petite croix pour retirer le son.
            const auto cross = text.removeFromRight (18.0f).withSizeKeepingCentre (12.0f, 12.0f);
            theme::drawIcon (g, 22, cross, row == hoverRow ? theme::text : theme::textFaint, 1.4f);
        }
        text.removeFromRight (4.0f);

        // Nom coupé proprement (« … ») s'il ne tient pas : jamais écrasé.
        g.setFont (theme::body (11.5f));
        g.setColour (playing ? theme::accent : theme::text);
        g.drawText (nameOf (*owner.results, item.sound), text, juce::Justification::centredLeft, true);
    }
}

void MapPage::SimilarList::mouseMove (const juce::MouseEvent& e)
{
    const auto row = rowAt (e.y);
    if (row != hoverRow)
    {
        hoverRow = row;
        setTooltip (row < 0 ? juce::String()
                    : owner.showShortlist ? juce::String::fromUTF8 ("Clic : écouter (le cercle de la carte suit) · double-clic : le choisir · croix : retirer · glisser : vers Ableton")
                                          : juce::String::fromUTF8 ("Clic : écouter (le cercle de la carte suit) · double-clic : voir ses voisins · glisser : vers Ableton"));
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

    // Présélection : la croix retire le son.
    if (downRow >= 0 && owner.showShortlist && e.x > getWidth() - 24 && owner.results != nullptr)
    {
        const auto sound = owner.listRows()[(size_t) downRow].sound;
        owner.state.setShortlisted (owner.results->sounds[(size_t) sound].path, false);
        owner.updateSelectionButtons();
        downRow = -1;
        repaint();
        owner.repaint (owner.side);
    }
}

void MapPage::SimilarList::mouseDrag (const juce::MouseEvent& e)
{
    const auto rows = owner.listRows();
    if (juce::isPositiveAndBelow (downRow, (int) rows.size()) && ! draggedOut && e.getDistanceFromDragStart() > 5)
    {
        draggedOut = true;
        owner.dragOut (rows[(size_t) downRow].sound, this);
    }
}

void MapPage::SimilarList::mouseUp (const juce::MouseEvent& e)
{
    const auto rows = owner.listRows();
    if (! draggedOut && juce::isPositiveAndBelow (downRow, (int) rows.size()) && downRow == rowAt (e.y) && e.getNumberOfClicks() == 1)
        owner.preview (rows[(size_t) downRow].sound);   // 3.3.1 : le cercle de la carte suit le son écouté

    downRow = -1;
}

void MapPage::SimilarList::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto row = rowAt (e.y);
    const auto rows = owner.listRows();
    if (juce::isPositiveAndBelow (row, (int) rows.size()))
        owner.focusSound (rows[(size_t) row].sound);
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
        const auto sound = owner.current();
        if (owner.results == nullptr || ! juce::isPositiveAndBelow (sound, (int) owner.results->sounds.size()))
            return;
        const auto& path = owner.results->sounds[(size_t) sound].path;
        owner.state.setFavourite (path, ! owner.state.isFavourite (path));
        owner.updateSelectionButtons();
    };

    pin.activeColour = theme::accent;
    pin.setTooltip (juce::String::fromUTF8 ("Présélection : mettre ce son de côté (ou l'enlever), sans l'envoyer sur une piste. La liste est dans l'onglet « Présél. » à droite"));
    pin.onClick = [this]
    {
        const auto sound = owner.current();
        if (owner.results == nullptr || ! juce::isPositiveAndBelow (sound, (int) owner.results->sounds.size()))
            return;
        const auto& path = owner.results->sounds[(size_t) sound].path;
        owner.state.setShortlisted (path, ! owner.state.isShortlisted (path));
        owner.updateSelectionButtons();
        owner.similar.repaint();
        owner.repaint (owner.side);
    };

    folder.setTooltip (juce::String::fromUTF8 ("Montrer le fichier dans l'Explorateur / le Finder"));
    folder.onClick = [this]
    {
        // 3.3.1 : le son écouté (liste, barre), pas celui choisi au départ.
        const auto sound = owner.current();
        if (owner.results != nullptr && juce::isPositiveAndBelow (sound, (int) owner.results->sounds.size()))
            owner.results->sounds[(size_t) sound].getFile().revealToUser();
    };

    for (auto* b : { &history, &pin, &heart, &folder })
        addAndMakeVisible (b);
}

void MapPage::SimilarityBar::resized()
{
    auto r = getLocalBounds().reduced (12, 9);
    folder.setBounds (r.removeFromRight (36));
    r.removeFromRight (8);
    heart.setBounds (r.removeFromRight (36));
    r.removeFromRight (8);
    pin.setBounds (r.removeFromRight (36));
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
        // 3.3.1 : on écoute ce son ; le cercle de la carte le suit, le son de départ reste marqué.
        owner.preview (owner.neighbours[(size_t) d].index);
    }
}
