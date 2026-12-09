#include "SortPage.h"

using namespace dko;

namespace
{
    constexpr int padColumns = 4;
    constexpr int playIdBase = 500000;
    constexpr int chipChange = 78, chipConfirm = 70;

    juce::String sourceLabel (Suggestion::Source s)
    {
        switch (s)
        {
            case Suggestion::Source::name:   return juce::String::fromUTF8 ("D'APRÈS LE NOM");
            case Suggestion::Source::folder: return juce::String::fromUTF8 ("D'APRÈS LE DOSSIER");
            case Suggestion::Source::sound:  return juce::String::fromUTF8 ("D'APRÈS LE SON");
            case Suggestion::Source::manual: return juce::String::fromUTF8 ("CHOISI À LA MAIN");
            case Suggestion::Source::none:   break;
        }
        return juce::String::fromUTF8 ("AUCUN INDICE");
    }

    void drawChip (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& text, juce::Colour colour)
    {
        g.setColour (colour.withAlpha (0.1f));
        g.fillRoundedRectangle (r, theme::smallRadius);
        g.setColour (colour.withAlpha (0.6f));
        g.drawRoundedRectangle (r.reduced (0.5f), theme::smallRadius, 1.0f);
        g.setColour (colour);
        g.setFont (theme::bold (11.5f));
        g.drawText (text, r, juce::Justification::centred);
    }
}

//==============================================================================
SortPage::Pad::Pad (SortPage& o, int c) : juce::Button (c >= 0 ? Category::name (c) : juce::String::fromUTF8 ("Nouvelle catégorie")), owner (o), category (c)
{
    setTooltip (c >= 0 ? juce::String::fromUTF8 ("Clic : voir ses sons · clic droit : renommer, changer la couleur")
                       : juce::String::fromUTF8 ("Créer votre propre catégorie (ex. log drum, one shots de piano)"));
}

void SortPage::Pad::clicked (const juce::ModifierKeys& mods)
{
    if (category < 0)
    {
        owner.askName (juce::String::fromUTF8 ("Nouvelle catégorie"), {}, [o = &owner] (juce::String name)
        {
            const auto c = o->state.createCategory (name);
            if (c >= 0)
                o->selectPad (c);
        });
        return;
    }
    if (mods.isPopupMenu())
        owner.showPadMenu (category, this);
    else
        owner.selectPad (category);
}

void SortPage::Pad::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (4.0f);

    if (category < 0)
    {
        // « + Nouvelle catégorie » : cadre en pointillés.
        g.setColour (over ? theme::raised.withAlpha (0.6f) : juce::Colours::transparentBlack);
        g.fillRoundedRectangle (r, theme::radius);
        juce::Path outline, dashed;
        outline.addRoundedRectangle (r.reduced (0.5f), theme::radius);
        const float dashes[] = { 4.0f, 4.0f };
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, outline, dashes, 2);
        g.setColour (theme::text.withAlpha (over ? 0.3f : 0.15f));
        g.fillPath (dashed);
        g.setColour (over ? theme::text : theme::textDim);
        g.setFont (theme::body (12.5f));
        g.drawFittedText (juce::String::fromUTF8 ("+\nNouvelle catégorie"), r.toNearestInt().reduced (6), juce::Justification::centred, 2, 1.0f);
        return;
    }
    const auto active = owner.currentPad == category;
    const auto count = owner.counts[(size_t) category];

    g.setColour (active ? theme::raised : (over ? theme::raised.withAlpha (0.7f) : theme::panel));
    g.fillRoundedRectangle (r, theme::radius);

    if (active)
    {
        g.setColour (theme::accent.withAlpha (0.18f));
        g.drawRoundedRectangle (r.expanded (1.5f), theme::radius + 1.5f, 3.0f);
        g.setColour (theme::accent);
        g.drawRoundedRectangle (r, theme::radius, 1.5f);
    }
    else
    {
        g.setColour (down ? theme::accent.withAlpha (0.5f) : theme::border);
        g.drawRoundedRectangle (r.reduced (0.5f), theme::radius, 1.0f);
    }

    auto inner = r.reduced (12.0f, 10.0f);
    // Couleur de la catégorie (la même partout : carte, pistes) : petite pastille devant le nom.
    auto nameRow = inner.removeFromTop (18.0f);
    g.setColour (theme::categoryColour (category));
    g.fillEllipse (nameRow.removeFromLeft (10.0f).withSizeKeepingCentre (8.0f, 8.0f));
    nameRow.removeFromLeft (6.0f);
    g.setFont (theme::bold (13.0f));
    g.setColour (count > 0 ? theme::text : theme::textDim);
    g.drawText (getButtonText(), nameRow.withTrimmedRight (14.0f), juce::Justification::centredLeft, true);

    g.setFont (theme::mono (juce::jlimit (16.0f, 26.0f, r.getHeight() * 0.28f)));
    g.setColour (active ? theme::accent : (count > 0 ? theme::text : theme::textDim.withAlpha (0.6f)));
    g.drawText (juce::String (count), inner, juce::Justification::bottomLeft);

    // LED ambre : des sons à vérifier dans ce pad (« Non classé » tant qu'il n'est pas vide).
    const auto warn = owner.unsure[(size_t) category] > 0 || (category == Category::unsorted && count > 0);
    theme::drawLed (g, { r.getRight() - 14.0f, r.getY() + 14.0f }, warn ? theme::amber : theme::accent, warn || count > 0, 7.0f);
}

//==============================================================================
SortPage::SortPage (AppState& s) : state (s)
{
    for (int c = 0; c < Category::count; ++c)
        addChildComponent (pads.add (new Pad (*this, c)));
    addAndMakeVisible (newPad);

    genreFilter.onChange = [this] { rebuild(); };
    kitFilter.onChange = [this] { rebuild(); };

    for (auto* chip : { &byTypeChip, &byKitChip })
    {
        theme::makeChip (*chip);
        chip->setClickingTogglesState (false);
        addAndMakeVisible (chip);
    }
    byTypeChip.onClick = [this] { byKit = false; list.deselectAllRows(); playingRow = -1; rebuild(); };
    byKitChip.onClick  = [this] { byKit = true;  list.deselectAllRows(); playingRow = -1; rebuild(); };
    genreFilter.setTooltip (juce::String::fromUTF8 ("Genre déduit du nom du pack ou du dossier du kit"));
    addAndMakeVisible (genreFilter);
    addAndMakeVisible (kitFilter);

    kitGenreButton.setTooltip (juce::String::fromUTF8 ("Donner un genre à tout ce kit en une fois"));
    kitGenreButton.onClick = [this] { chooseKitGenre(); };
    addChildComponent (kitGenreButton);

    list.setRowHeight (44);
    list.setColour (juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    list.setMultipleSelectionEnabled (true);
    addAndMakeVisible (list);

    confirmButton.setTooltip (juce::String::fromUTF8 ("Accepter la catégorie suggérée pour tous les sons « à vérifier » de ce pad"));
    confirmButton.onClick = [this]
    {
        std::vector<int> toConfirm;
        for (auto i : rows)
            if (! state.isSure (i))
                toConfirm.push_back (i);
        state.setCategory (toConfirm, currentPad);
    };
    changeAllButton.setTooltip (juce::String::fromUTF8 ("Déplacer les sons sélectionnés (ou tous ceux du pad) vers une autre catégorie"));
    changeAllButton.onClick = [this]
    {
        std::vector<int> sounds;
        const auto selection = list.getSelectedRows();
        for (int i = 0; i < selection.size(); ++i)
            if (juce::isPositiveAndBelow (selection[i], (int) rows.size()))
                sounds.push_back (rows[(size_t) selection[i]]);
        if (sounds.empty())
            sounds = rows;
        changeCategory (sounds, &changeAllButton);
    };

    theme::makePrimary (createButton);
    createButton.onClick = [this] { state.requestCreateLibrary(); };

    for (auto* b : { &confirmButton, &changeAllButton, &createButton })
        addAndMakeVisible (b);

    state.addChangeListener (this);
    changeListenerCallback (nullptr);
}

SortPage::~SortPage()
{
    state.removeChangeListener (this);
}

void SortPage::visibilityChanged()
{
    if (! isVisible() && playingRow >= 0)
    {
        state.stop();
        playingRow = -1;
    }
}

void SortPage::changeListenerCallback (juce::ChangeBroadcaster*)
{
    if (state.getResults() != results)
    {
        results = state.getResults();
        rebuildFilters();
    }

    createButton.setEnabled (results != nullptr && ! results->sounds.empty() && ! state.isScanning() && ! state.isBuilding());
    rebuild();
}

void SortPage::rebuildFilters()
{
    const auto genre = genreFilter.getText();
    const auto kitIndex = kitFilter.getSelectedId() - 2;
    const auto kit = juce::isPositiveAndBelow (kitIndex, kitPaths.size()) ? kitPaths[kitIndex] : juce::String();

    std::set<juce::String> kits;
    std::set<juce::String> genres;
    if (results != nullptr)
        for (int i = 0; i < (int) results->sounds.size(); ++i)
            if (state.isInLibrary (i))
                kits.insert (state.kitOf (i));

    for (auto& k : kits)
        if (const auto g = state.genreOfKit (k); g.isNotEmpty())
            genres.insert (g);

    genreFilter.clear (juce::dontSendNotification);
    genreFilter.addItem ("Tous les genres", 1);
    int id = 2;
    for (auto& g : genres)
        genreFilter.addItem (g, id++);
    genreFilter.addItem ("Sans genre", id);

    kitPaths.clear();
    kitFilter.clear (juce::dontSendNotification);
    kitFilter.addItem ("Tous les kits", 1);
    for (auto& k : kits)
    {
        kitPaths.add (k);
        kitFilter.addItem (juce::File (k).getFileName(), kitPaths.size() + 1);
    }

    // Garde le filtre choisi s'il existe encore.
    genreFilter.setSelectedId (1, juce::dontSendNotification);
    for (int i = 0; i < genreFilter.getNumItems(); ++i)
        if (genreFilter.getItemText (i) == genre)
            genreFilter.setSelectedItemIndex (i, juce::dontSendNotification);

    kitFilter.setSelectedId (kitPaths.contains (kit) ? kitPaths.indexOf (kit) + 2 : 1, juce::dontSendNotification);
}

bool SortPage::passesFilters (int i) const
{
    const auto kit = state.kitOf (i);
    const auto kitIndex = kitFilter.getSelectedId() - 2;

    if (juce::isPositiveAndBelow (kitIndex, kitPaths.size()) && kitPaths[kitIndex] != kit)
        return false;

    if (genreFilter.getSelectedId() > 1)
    {
        const auto genre = state.genreOfKit (kit);
        const auto wanted = genreFilter.getSelectedId() == genreFilter.getNumItems() ? juce::String() : genreFilter.getText();
        if (genre != wanted)
            return false;
    }

    return true;
}

void SortPage::rebuild()
{
    counts.fill (0);
    unsure.fill (0);
    rows.clear();

    if (results != nullptr)
    {
        for (int i = 0; i < (int) results->sounds.size(); ++i)
        {
            if (! state.isInLibrary (i) || ! passesFilters (i))
                continue;

            const auto c = state.categoryOf (i);
            ++counts[(size_t) c];
            if (! state.isSure (i))
                ++unsure[(size_t) c];
            if (byKit || c == currentPad)
                rows.push_back (i);
        }

        std::sort (rows.begin(), rows.end(), [this] (int a, int b)
        {
            if (byKit)
            {
                const auto ka = juce::File (state.kitOf (a)).getFileName(), kb = juce::File (state.kitOf (b)).getFileName();
                if (ka != kb)
                    return ka.compareNatural (kb) < 0;
                if (state.categoryOf (a) != state.categoryOf (b))
                    return state.categoryOf (a) < state.categoryOf (b);
            }
            const auto sa = state.isSure (a), sb = state.isSure (b);
            if (sa != sb)
                return ! sa;   // les « à vérifier » d'abord
            return results->sounds[(size_t) a].getFile().getFileName().compareNatural (results->sounds[(size_t) b].getFile().getFileName()) < 0;
        });
    }

    byTypeChip.setToggleState (! byKit, juce::dontSendNotification);
    byKitChip.setToggleState (byKit, juce::dontSendNotification);

    const auto kitIndex = kitFilter.getSelectedId() - 2;
    const auto hasKit = juce::isPositiveAndBelow (kitIndex, kitPaths.size());
    kitGenreButton.setVisible (hasKit);
    if (hasKit)
    {
        const auto genre = state.genreOfKit (kitPaths[kitIndex]);
        kitGenreButton.setButtonText (juce::String::fromUTF8 ("Genre du kit : ") + (genre.isEmpty() ? juce::String::fromUTF8 ("—") : genre)
                                      + juce::String::fromUTF8 ("  ▾"));
    }

    const auto toConfirm = unsure[(size_t) currentPad];
    confirmButton.setEnabled (toConfirm > 0);
    confirmButton.setButtonText (juce::String::fromUTF8 ("Valider les suggestions") + (toConfirm > 0 ? " (" + juce::String (toConfirm) + ")" : juce::String()));
    changeAllButton.setEnabled (! rows.empty());

    list.updateContent();
    list.repaint();
    if (! Category::isUsed (currentPad))
        currentPad = Category::kick;
    for (auto* p : pads)
    {
        p->setButtonText (Category::name (p->category));
        p->setVisible (Category::isUsed (p->category));
        p->repaint();
    }
    bool freeSlot = false;
    for (int c = Category::firstCustom; c < Category::count; ++c)
        freeSlot = freeSlot || ! Category::isUsed (c);
    newPad.setVisible (freeSlot);
    resized();
    repaint();
}

void SortPage::askName (const juce::String& title, const juce::String& current, std::function<void (juce::String)> done)
{
    nameWindow = std::make_unique<juce::AlertWindow> (title, juce::String::fromUTF8 ("Nom de la catégorie (il sert aussi de nom de dossier dans la bibliothèque propre) :"),
                                                      juce::MessageBoxIconType::NoIcon);
    nameWindow->setLookAndFeel (&getLookAndFeel());
    nameWindow->addTextEditor ("name", current);
    nameWindow->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    nameWindow->addButton ("Annuler", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<SortPage> safe (this);
    nameWindow->enterModalState (true, juce::ModalCallbackFunction::create ([safe, done] (int result)
    {
        if (safe == nullptr || safe->nameWindow == nullptr)
            return;
        const auto text = safe->nameWindow->getTextEditorContents ("name").trim();
        safe->nameWindow.reset();
        if (result == 1 && text.isNotEmpty())
            done (text);
    }), false);
}

void SortPage::showPadMenu (int category, juce::Component* anchor)
{
    // Palette proposée : bien distincte sur le fond sombre.
    static const juce::uint32 palette[] = { 0xffe0503a, 0xffe8873a, 0xffd9a93a, 0xffb8b03a, 0xffa3c25c, 0xff5fd08a,
                                            0xff3fb8b0, 0xff8ad0d0, 0xff4fa3e0, 0xff3a5fc8, 0xff8c9be8, 0xff9b6fd6,
                                            0xffd45fd0, 0xffc2307a, 0xfff29bc4, 0xff8a5a36, 0xffe6e1d3, 0xff7e7a72 };
    juce::PopupMenu menu, colours;
    menu.setLookAndFeel (&getLookAndFeel());
    menu.addSectionHeader (Category::name (category));
    menu.addItem (1, juce::String::fromUTF8 ("Renommer…"));
    for (int i = 0; i < (int) std::size (palette); ++i)
    {
        juce::PopupMenu::Item item (juce::String::fromUTF8 ("●●●●"));
        item.itemID = 100 + i;
        item.colour = juce::Colour (palette[i]);
        item.isTicked = theme::categoryColour (category).getARGB() == palette[i];
        colours.addItem (item);
    }
    colours.addSeparator();
    colours.addItem (99, juce::String::fromUTF8 ("Couleur d'origine"), Category::colourOverride (category) != 0);
    menu.addSubMenu ("Couleur", colours);
    if (category < Category::firstCustom)
        menu.addItem (2, juce::String::fromUTF8 ("Nom d'origine (") + Category::defaultName (category) + ")", Category::name (category) != Category::defaultName (category));
    else
        menu.addItem (3, juce::String::fromUTF8 ("Supprimer la catégorie (ses sons repassent en « Non classé »)"));

    juce::Component::SafePointer<SortPage> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (anchor), [safe, category] (int id)
    {
        if (safe == nullptr || id == 0)
            return;
        auto& st = safe->state;
        if (id == 1)
            safe->askName (juce::String::fromUTF8 ("Renommer la catégorie"), Category::name (category),
                           [safe, category] (juce::String name) { if (safe != nullptr) safe->state.setCategoryName (category, name); });
        else if (id == 2)  st.setCategoryName (category, {});
        else if (id == 3)  st.deleteCategory (category);
        else if (id == 99) st.setCategoryColour (category, 0);
        else if (id >= 100 && id - 100 < (int) std::size (palette)) st.setCategoryColour (category, palette[id - 100]);
    });
}

void SortPage::selectPad (int category)
{
    currentPad = category;
    byKit = false;
    list.deselectAllRows();
    playingRow = -1;
    rebuild();
}

void SortPage::changeCategory (std::vector<int> sounds, juce::Component* anchor)
{
    juce::PopupMenu menu;
    menu.setLookAndFeel (&getLookAndFeel());
    menu.addSectionHeader (sounds.size() == 1 ? juce::String::fromUTF8 ("Ranger ce son dans")
                                              : juce::String::fromUTF8 ("Ranger ces ") + juce::String ((int) sounds.size()) + juce::String::fromUTF8 (" sons dans"));
    for (int c = 0; c < Category::count; ++c)
        if (Category::isUsed (c))
            menu.addItem (c + 1, Category::name (c), true, sounds.size() == 1 && state.categoryOf (sounds.front()) == c);

    auto options = juce::PopupMenu::Options().withParentComponent (getTopLevelComponent());
    options = anchor != nullptr ? options.withTargetComponent (anchor) : options.withMousePosition();

    menu.showMenuAsync (options, [this, sounds] (int result)
    {
        if (result > 0)
            state.setCategory (sounds, result - 1);
    });
}

void SortPage::chooseKitGenre()
{
    const auto kitIndex = kitFilter.getSelectedId() - 2;
    if (! juce::isPositiveAndBelow (kitIndex, kitPaths.size()))
        return;

    const auto kit = kitPaths[kitIndex];
    const auto current = state.genreOfKit (kit);
    const auto names = state.genreNames();

    juce::PopupMenu menu;
    menu.setLookAndFeel (&getLookAndFeel());
    menu.addSectionHeader (juce::String::fromUTF8 ("Genre de « ") + juce::File (kit).getFileName() + juce::String::fromUTF8 (" »"));
    for (int i = 0; i < names.size(); ++i)
        menu.addItem (i + 1, names[i], true, names[i] == current);
    menu.addSeparator();
    menu.addItem (1000, juce::String::fromUTF8 ("Revenir à la suggestion"), state.isGenreManual (kit));

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&kitGenreButton).withParentComponent (getTopLevelComponent()),
                        [this, kit, names] (int result)
                        {
                            if (result == 1000)
                                state.setKitGenre (kit, {});
                            else if (result > 0)
                                state.setKitGenre (kit, names[result - 1]);
                            rebuildFilters();
                            rebuild();
                        });
}

void SortPage::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selectedRow)
{
    if (results == nullptr || ! juce::isPositiveAndBelow (row, (int) rows.size()))
        return;

    const auto i = rows[(size_t) row];
    const auto& s = results->sounds[(size_t) i];
    const auto sure = state.isSure (i);
    auto r = juce::Rectangle<float> ((float) w, (float) h).reduced (0.0f, 2.0f);

    if (selectedRow)
    {
        g.setColour (theme::raised);
        g.fillRoundedRectangle (r, theme::smallRadius);
        g.setColour (theme::accent);
        g.fillRect (r.withWidth (2.0f).reduced (0.0f, 6.0f));
    }

    const auto playing = row == playingRow && state.getPlayer().isPlaying() && state.getPlayer().getPlayingId() == playIdBase + row;

    // Bouton lecture : petit triangle.
    {
        auto play = juce::Rectangle<float> (14.0f, r.getCentreY() - 7.0f, 14.0f, 14.0f);
        juce::Path tri;
        tri.addTriangle (play.getX() + 2.0f, play.getY(), play.getX() + 2.0f, play.getBottom(), play.getRight(), play.getCentreY());
        g.setColour (playing ? theme::accent : theme::textDim);
        g.fillPath (tri);
    }

    auto right = r.removeFromRight ((float) (chipChange + chipConfirm + 18));
    drawChip (g, right.removeFromRight ((float) chipChange).withSizeKeepingCentre ((float) chipChange - 6.0f, 24.0f),
              juce::String::fromUTF8 ("Changer ▾"), theme::text);
    if (! sure)
        drawChip (g, right.removeFromRight ((float) chipConfirm).withSizeKeepingCentre ((float) chipConfirm - 8.0f, 24.0f),
                  juce::String::fromUTF8 ("✓ Valider"), theme::accent);

    auto text = r.withTrimmedLeft (40.0f);
    g.setFont (theme::bold (13.0f));
    g.setColour (playing ? theme::accent : theme::text);
    g.drawText (s.getFile().getFileName(), text.removeFromTop (r.getHeight() * 0.55f).withTrimmedTop (3.0f), juce::Justification::bottomLeft, true);

    auto sub = text.withTrimmedTop (2.0f);
    if (! sure)
        sub.removeFromLeft (theme::drawLedLabel (g, sub.getX(), sub.getY() + 7.0f, theme::amber, juce::String::fromUTF8 ("À VÉRIFIER")) + 6.0f);

    g.setFont (theme::label (9.5f));
    g.setColour (theme::textDim);
    const auto kitName = juce::File (state.kitOf (i)).getFileName();
    g.drawText (sourceLabel (state.sourceOf (i)) + juce::String::fromUTF8 ("  ·  ")
                  + (byKit ? kitName.toUpperCase() + juce::String::fromUTF8 ("  ·  ") + Category::name (state.categoryOf (i)).toUpperCase() : kitName.toUpperCase()),
                sub.withHeight (14.0f), juce::Justification::centredLeft, true);

    g.setColour (theme::border.withAlpha (0.6f));
    g.fillRect (juce::Rectangle<float> (12.0f, (float) h - 1.0f, (float) w - 24.0f, 1.0f));
}

void SortPage::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (results == nullptr || ! juce::isPositiveAndBelow (row, (int) rows.size()))
        return;

    const auto i = rows[(size_t) row];
    const auto w = list.getVisibleRowWidth();

    if (e.x > w - chipChange)
    {
        changeCategory ({ i }, nullptr);
        return;
    }

    if (e.x > w - chipChange - chipConfirm - 18 && ! state.isSure (i))
    {
        state.setCategory ({ i }, state.categoryOf (i));
        return;
    }

    if (e.mods.isShiftDown() || e.mods.isCommandDown())
        return;   // sélection multiple, sans lecture

    // Clic sur le nom : écoute (un second clic arrête).
    if (playingRow == row && state.getPlayer().isPlaying())
    {
        state.stop();
        playingRow = -1;
        list.repaint();
        return;
    }

    playingRow = row;
    const auto id = playIdBase + row;
    state.loadClip (results->sounds[(size_t) i].path, [this, id] (std::shared_ptr<const AudioClip> clip)
    {
        if (playingRow + playIdBase == id && clip != nullptr)
            state.play (clip, clip->onset, id);
        list.repaint();
    });
    list.repaint();
}

void SortPage::resized()
{
    auto r = getLocalBounds().reduced (16);

    filterBar = r.removeFromTop (30);
    auto f = filterBar;
    genreFilter.setBounds (f.removeFromLeft (180));
    f.removeFromLeft (8);
    kitFilter.setBounds (f.removeFromLeft (220));
    f.removeFromLeft (8);
    kitGenreButton.setBounds (f.removeFromLeft (220));
    byKitChip.setBounds (f.removeFromRight (112).reduced (0, 1));
    f.removeFromRight (6);
    byTypeChip.setBounds (f.removeFromRight (92).reduced (0, 1));
    r.removeFromTop (12);

    footer = r.removeFromBottom (44);
    auto foot = footer.withTrimmedTop (8);
    createButton.setBounds (foot.removeFromRight (260));

    // Grille à gauche, liste à droite.
    grid = r.removeFromLeft (juce::jmin (r.getWidth() / 2, 470));
    r.removeFromLeft (16);
    listPane = r;

    int shown = 0;
    for (auto* p : pads)
        shown += p->isVisible() ? 1 : 0;
    if (newPad.isVisible())
        ++shown;
    const auto rowsOfPads = juce::jmax (1, (shown + padColumns - 1) / padColumns);
    const auto padW = grid.getWidth() / padColumns;
    const auto padH = juce::jmin (padW, grid.getHeight() / rowsOfPads);
    int slot = 0;
    for (auto* p : pads)
        if (p->isVisible())
        {
            p->setBounds (grid.getX() + (slot % padColumns) * padW, grid.getY() + (slot / padColumns) * padH, padW, padH);
            ++slot;
        }
    newPad.setBounds (grid.getX() + (slot % padColumns) * padW, grid.getY() + (slot / padColumns) * padH, padW, padH);

    auto lp = listPane.reduced (6);
    lp.removeFromTop (44);
    auto actions = lp.removeFromBottom (40).withTrimmedTop (6);
    confirmButton.setBounds (actions.removeFromLeft (220));
    actions.removeFromLeft (8);
    changeAllButton.setBounds (actions.removeFromLeft (140));
    list.setBounds (lp);
}

void SortPage::paint (juce::Graphics& g)
{
    theme::drawLine (g, listPane.toFloat(), true);

    auto head = listPane.reduced (18, 0).removeFromTop (50).toFloat();
    g.setColour (theme::text);
    g.setFont (theme::title (18.0f));
    const auto kitShown = kitFilter.getSelectedId() > 1 ? kitFilter.getText() : juce::String::fromUTF8 ("Tous les drumkits");
    g.drawText (byKit ? kitShown : Category::name (currentPad), head, juce::Justification::centredLeft);

    g.setFont (theme::mono (12.0f));
    g.setColour (theme::textDim);
    g.drawText (juce::String ((int) rows.size()) + " sons", head, juce::Justification::centredRight);

    if (rows.empty())
    {
        g.setFont (theme::body());
        g.setColour (theme::textDim);
        const auto text = results == nullptr || results->sounds.empty()
                              ? juce::String::fromUTF8 ("Aucun scan pour l'instant.\nAjoutez un dossier dans la page Bibliothèque.")
                              : juce::String::fromUTF8 ("Aucun son dans cette catégorie.");
        g.drawFittedText (text, list.getBounds(), juce::Justification::centred, 3, 1.0f);
    }

    // Pied de page : ce qui ira dans la bibliothèque.
    int total = 0, toCheck = 0;
    for (int c = 0; c < Category::count; ++c)
    {
        total += counts[(size_t) c];
        toCheck += unsure[(size_t) c];
    }

    auto info = footer.withTrimmedTop (8).withTrimmedRight (280).toFloat();
    if (toCheck > 0)
        info.removeFromLeft (theme::drawLedLabel (g, info.getX(), info.getCentreY(), theme::amber,
                                                  juce::String (toCheck) + juce::String::fromUTF8 (" À VÉRIFIER")) + 12.0f);
    g.setFont (theme::body (12.0f));
    g.setColour (theme::textDim);
    g.drawText (juce::String (total) + juce::String::fromUTF8 (" sons uniques, un dossier par catégorie. Les corrections sont enregistrées aussitôt ; rien n'est copié avant « Créer »."),
                info, juce::Justification::centredLeft, true);
}
