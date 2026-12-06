#include "MainView.h"
#include "PluginProcessor.h"
#include "AppState.h"

namespace
{
    constexpr int sidebarWidth = 228;
    constexpr int topBarHeight = 64;
    constexpr int headerHeight = 76;
    constexpr int bannerHeight = 44;
    constexpr int navHeight = 42;
    constexpr int pagePad = 18;         // + la marge de 16 px de chaque page = 34 px comme la maquette

    int iconFor (int page)
    {
        // Ordre des pages : accueil, dossiers, doublons, tri, carte, journal, réglages (même ordre que theme::drawIcon).
        return page;
    }

    juce::String spaced (int n)
    {
        // 2431 → « 2 431 »
        auto s = juce::String (n);
        for (int i = s.length() - 3; i > 0; i -= 3)
            s = s.substring (0, i) + juce::String::fromUTF8 (" ") + s.substring (i);
        return s;
    }
}

MainView::NavButton::NavButton (MainView& o, Page p, juce::String label)
    : juce::Button (std::move (label)), owner (o), page (p)
{
    onClick = [this] { owner.showPage (page); };
}

void MainView::NavButton::paintButton (juce::Graphics& g, bool over, bool)
{
    const auto active = owner.current == page;
    auto r = getLocalBounds().toFloat().withTrimmedLeft (16.0f).withTrimmedRight (16.0f);

    if (active)
    {
        g.setColour (theme::raised);
        g.fillRoundedRectangle (r, theme::radius);
        g.setColour (theme::accent);
        g.fillRoundedRectangle (juce::Rectangle<float> (0.0f, r.getY() + 9.0f, 3.0f, r.getHeight() - 18.0f), 1.5f);
    }
    else if (over)
    {
        g.setColour (theme::raised.withAlpha (0.5f));
        g.fillRoundedRectangle (r, theme::radius);
    }

    auto in = r.reduced (12.0f, 0.0f);
    const auto iconColour = active ? theme::accent : (over ? theme::text : juce::Colour (0xffc4c6cd));
    theme::drawIcon (g, iconFor ((int) page), in.removeFromLeft (18.0f).withSizeKeepingCentre (18.0f, 18.0f), iconColour, 1.7f);
    in.removeFromLeft (12.0f);

    // À droite : un compteur discret, ou une pastille bleue pour les doublons à vérifier.
    juce::String count;
    bool badge = false;
    const auto results = owner.state.getResults();
    switch (page)
    {
        case home:       count = results != nullptr && ! results->sounds.empty() ? spaced ((int) results->sounds.size()) : juce::String(); break;
        case library:    count = owner.state.getSettings().folders.isEmpty() ? juce::String() : juce::String (owner.state.getSettings().folders.size()); break;
        case duplicates: count = owner.state.countToCheck() > 0 ? juce::String (owner.state.countToCheck()) : juce::String(); badge = true; break;
        case sorting:    count = owner.state.countUnsureInLibrary() > 0 ? juce::String (owner.state.countUnsureInLibrary()) : juce::String(); break;
        case journal:    count = owner.state.getJournal().empty() ? juce::String() : juce::String ((int) owner.state.getJournal().size()); break;
        default: break;
    }

    if (count.isNotEmpty())
    {
        if (badge)
        {
            g.setFont (theme::bold (11.0f));
            const auto w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), count) + 14.0f;
            const auto pill = in.removeFromRight (w).withSizeKeepingCentre (w, 19.0f);
            g.setColour (theme::accent);
            g.fillRoundedRectangle (pill, 9.5f);
            g.setColour (juce::Colours::white);
            g.drawText (count, pill, juce::Justification::centred);
        }
        else
        {
            g.setFont (theme::body (11.5f));
            g.setColour (theme::textDim);
            g.drawText (count, in.removeFromRight (50.0f), juce::Justification::centredRight);
        }
    }

    g.setFont (active ? theme::bold (13.5f) : theme::body (13.5f));
    g.setColour (active ? juce::Colours::white : (over ? theme::text : juce::Colour (0xffc4c6cd)));
    g.drawText (getButtonText(), in, juce::Justification::centredLeft, true);
}

void MainView::RoundButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (down ? theme::raised.darker (0.2f) : (over && isEnabled() ? theme::raised.brighter (0.1f) : theme::raised));
    g.fillEllipse (r);
    theme::drawIcon (g, icon, r.withSizeKeepingCentre (17.0f, 17.0f), isEnabled() ? juce::Colour (0xffc4c6cd) : theme::textFaint, 1.8f);
}

//==============================================================================
MainView::MainView (PluginProcessor& p)
    : AudioProcessorEditor (p),
      state (p.getAppState()),
      homePage (state),
      libraryPage (state),
      duplicatesPage (state),
      sortPage (state),
      mapPage (state),
      journalPage (state),
      settingsPage (state),
      createPanel (state)
{
    setLookAndFeel (&lookAndFeel);

    const std::pair<Page, const char*> pages[] = {
        { home, "Accueil" }, { library, "Dossiers" }, { duplicates, "Doublons" }, { sorting, "Tri" },
        { soundMap, "Carte des sons" }, { journal, "Journal" }, { settings, "Réglages" } };

    for (auto& [page, label] : pages)
        addAndMakeVisible (nav.add (new NavButton (*this, page, juce::String::fromUTF8 (label))));

    theme::makePrimary (bannerButton);
    refreshButton.setTooltip (juce::String::fromUTF8 ("Actualiser : relit seulement ce qui a changé dans vos dossiers"));
    refreshButton.onClick = [this] { state.refresh(); };
    bannerButton.onClick = [this] { state.refresh(); };
    addAndMakeVisible (refreshButton);
    addChildComponent (bannerButton);

    addFolderButton.onClick = [this] { homePage.chooseFolder(); };
    addChildComponent (addFolderButton);

    theme::makeWhite (createNowButton);
    createNowButton.onClick = [this] { state.requestCreateLibrary(); };
    addChildComponent (createNowButton);

    homePage.onNavigate = [this] (HomePage::Target t) { showPage (t == HomePage::Target::folders ? library : duplicates); };

    for (auto* page : std::initializer_list<juce::Component*> { &homePage, &libraryPage, &duplicatesPage, &sortPage, &mapPage, &journalPage, &settingsPage })
        addChildComponent (page);

    addChildComponent (createPanel);
    createPanel.onClose = [this] { showPage (current); };
    state.onCreateLibraryRequested = [this]
    {
        createPanel.setBounds (getLocalBounds());
        createPanel.open();
    };

    state.onShowOnMapRequested = [this] (int sound)
    {
        showPage (soundMap);
        mapPage.focusSound (sound);
    };

    state.addChangeListener (this);
    state.windowOpened();

    showPage (home);

    setResizable (true, true);
    setResizeLimits (960, 600, 2400, 1600);
    setSize (1240, 780);
    changeListenerCallback (nullptr);
}

MainView::~MainView()
{
    state.onCreateLibraryRequested = nullptr;
    state.onShowOnMapRequested = nullptr;
    state.removeChangeListener (this);
    state.stop();
    setLookAndFeel (nullptr);
}

juce::String MainView::pageTitle (Page p) const
{
    switch (p)
    {
        case home:       return "Accueil";
        case library:    return "Dossiers";
        case duplicates: return "Doublons";
        case sorting:    return "Tri";
        case soundMap:   return "Carte des sons";
        case journal:    return "Journal";
        case settings:   return juce::String::fromUTF8 ("Réglages");
        case numPages:   break;
    }
    return {};
}

juce::String MainView::overline() const
{
    if (state.isScanning())
    {
        const auto& progress = state.getProgress();
        const auto phase = progress.phase.load();
        return phase == 1 ? juce::String::fromUTF8 ("LECTURE DES DOSSIERS…")
             : phase == 3 ? juce::String::fromUTF8 ("RECHERCHE DES DOUBLONS…")
             : phase == 2 ? "ANALYSE  " + juce::String (progress.done.load()) + " / " + juce::String (progress.total.load())
                          : juce::String::fromUTF8 ("CHARGEMENT…");
    }

    if (state.isBuilding())
        return juce::String::fromUTF8 ("COPIE DE LA BIBLIOTHÈQUE  ") + juce::String (state.getBuildProgress().done.load())
               + " / " + juce::String (state.getBuildProgress().total.load());

    if (current == home)
        return "VUE D'ENSEMBLE";

    const auto r = state.getResults();
    if (r == nullptr || r->sounds.empty())
        return juce::String::fromUTF8 ("AUCUN SCAN POUR L'INSTANT");

    const auto toCheck = state.countToCheck();
    return spaced ((int) r->sounds.size()) + juce::String::fromUTF8 (" SONS  ·  ") + juce::String (toCheck)
           + (toCheck > 1 ? juce::String::fromUTF8 (" GROUPES À VÉRIFIER") : juce::String::fromUTF8 (" GROUPE À VÉRIFIER"));
}

void MainView::showPage (Page p)
{
    current = p;
    juce::Component* pages[] = { &homePage, &libraryPage, &duplicatesPage, &sortPage, &mapPage, &journalPage, &settingsPage };

    for (int i = 0; i < numPages; ++i)
        pages[i]->setVisible (i == (int) p);

    addFolderButton.setVisible (p == home);

    if (p == duplicates)
        duplicatesPage.grabKeyboardFocus();

    for (auto* b : nav)
        b->repaint();
    repaint (header);
}

void MainView::changeListenerCallback (juce::ChangeBroadcaster*)
{
    const auto scanning = state.isScanning();
    refreshButton.setEnabled (! scanning && ! state.getSettings().folders.isEmpty());

    const auto showBanner = ! scanning && state.getChanges().any();
    const auto results = state.getResults();
    const auto showCard = results != nullptr && ! results->sounds.empty();

    if (showBanner != bannerButton.isVisible() || showCard != createNowButton.isVisible())
    {
        bannerButton.setVisible (showBanner);
        createNowButton.setVisible (showCard);
        resized();
    }

    createNowButton.setEnabled (! scanning && ! state.isBuilding());

    if (scanning && ! isTimerRunning())
        startTimerHz (12);

    for (auto* b : nav)
        b->repaint();
    repaint (header);
    repaint (banner);
    repaint (helpCard);
}

void MainView::timerCallback()
{
    // Pendant un scan : barre de progression et compteur.
    const auto scanning = state.isScanning();
    const auto& progress = state.getProgress();
    const auto total = progress.total.load();
    shownProgress = total > 0 ? (float) progress.done.load() / (float) total : 0.0f;

    repaint (header.withHeight (headerHeight + 4));

    if (! scanning)
    {
        stopTimer();
        changeListenerCallback (nullptr);
    }
}

void MainView::resized()
{
    auto r = getLocalBounds();
    sidebar = r.removeFromLeft (sidebarWidth);

    auto navArea = sidebar.withTrimmedTop (132);
    for (auto* b : nav)
    {
        b->setBounds (navArea.removeFromTop (navHeight));
        navArea.removeFromTop (3);
    }

    helpCard = createNowButton.isVisible() ? sidebar.reduced (16, 0).withTrimmedBottom (22).removeFromBottom (150) : juce::Rectangle<int>();
    if (! helpCard.isEmpty())
        createNowButton.setBounds (helpCard.reduced (16, 0).withTrimmedBottom (16).removeFromBottom (36));

    topBar = r.removeFromTop (topBarHeight);
    refreshButton.setBounds (topBar.withTrimmedRight (34).removeFromRight (38).withSizeKeepingCentre (38, 38).translated (0, 4));

    header = r.removeFromTop (headerHeight);
    addFolderButton.setBounds (header.withTrimmedRight (34).removeFromRight (196).withSizeKeepingCentre (196, 42).translated (0, 2));

    banner = bannerButton.isVisible() ? r.removeFromTop (bannerHeight) : juce::Rectangle<int>();
    if (! banner.isEmpty())
        bannerButton.setBounds (banner.reduced (34, 5).removeFromRight (120));

    createPanel.setBounds (getLocalBounds());

    content = r.reduced (pagePad, 0);
    for (auto* page : std::initializer_list<juce::Component*> { &homePage, &libraryPage, &duplicatesPage, &sortPage, &mapPage, &journalPage, &settingsPage })
        page->setBounds (content);
}

void MainView::paint (juce::Graphics& g)
{
    g.fillAll (theme::background);

    // Barre latérale : logo, titre de section, encart « Bibliothèque propre ».
    theme::drawLine (g, sidebar.toFloat().withX ((float) sidebar.getRight() - 1.0f), true);

    const auto logo = juce::Rectangle<float> (22.0f, 40.0f, 34.0f, 34.0f);
    theme::drawLogo (g, logo);
    g.setColour (theme::text);
    g.setFont (theme::bold (14.5f).withExtraKerningFactor (0.03f));
    g.drawFittedText ("DRUMKIT\nORGANIZER", juce::Rectangle<int> (66, 34, sidebarWidth - 80, 46), juce::Justification::centredLeft, 2);

    g.setFont (theme::label());
    g.setColour (theme::textFaint);
    g.drawText (juce::String::fromUTF8 ("BIBLIOTHÈQUE"), juce::Rectangle<int> (30, 104, 160, 18), juce::Justification::centredLeft);

    if (! helpCard.isEmpty())
    {
        auto card = helpCard.toFloat();
        g.setColour (juce::Colour (0xff15161b));
        g.fillRoundedRectangle (card, 14.0f);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawRoundedRectangle (card.reduced (0.5f), 14.0f, 1.0f);

        auto in = card.reduced (16.0f, 16.0f);
        g.setColour (theme::text);
        g.setFont (theme::bold (13.5f));
        g.drawText (juce::String::fromUTF8 ("Bibliothèque propre"), in.removeFromTop (20.0f), juce::Justification::centredLeft);

        int unique = 0;
        if (auto results = state.getResults())
            for (int i = 0; i < (int) results->sounds.size(); ++i)
                if (state.isInLibrary (i))
                    ++unique;

        g.setColour (theme::textDim);
        g.setFont (theme::body (12.0f));
        g.drawFittedText (spaced (unique) + juce::String::fromUTF8 (" sons uniques prêts à être copiés dans un nouveau dossier."),
                          in.removeFromTop (58.0f).toNearestInt(), juce::Justification::centredLeft, 3);
    }

    // En-tête : petite ligne d'état en majuscules, puis le titre de la page.
    auto h = header.reduced (34, 0).toFloat();
    g.setFont (theme::label());
    g.setColour (state.isScanning() ? theme::accent : theme::textDim);
    g.drawText (overline(), h.withTrimmedTop (8.0f).withHeight (18.0f), juce::Justification::centredLeft, true);
    g.setColour (theme::text);
    g.setFont (theme::title (28.0f));
    g.drawText (pageTitle (current), h.withTrimmedTop (26.0f).withHeight (40.0f), juce::Justification::centredLeft);

    // Barre de progression sous l'en-tête pendant un scan.
    if (state.isScanning())
    {
        const auto bar = juce::Rectangle<float> ((float) header.getX() + 34.0f, (float) header.getBottom() - 4.0f,
                                                 (float) header.getWidth() - 68.0f, 3.0f);
        g.setColour (theme::raised);
        g.fillRoundedRectangle (bar, 1.5f);
        const auto done = bar.withWidth (bar.getWidth() * juce::jmax (0.02f, shownProgress));
        g.setGradientFill (theme::mainGradient (bar));
        g.fillRoundedRectangle (done, 1.5f);
    }

    // Bannière : les dossiers ont changé depuis le dernier scan.
    if (! banner.isEmpty())
    {
        auto b = banner.reduced (34, 4).toFloat();
        g.setColour (theme::amber.withAlpha (0.1f));
        g.fillRoundedRectangle (b, theme::radius);

        const auto& c = state.getChanges();
        const auto text = juce::String::fromUTF8 ("Des changements ont été détectés  ·  ")
                        + juce::String (c.added) + " nouveau(x), " + juce::String (c.modified) + juce::String::fromUTF8 (" modifié(s), ")
                        + juce::String (c.removed) + juce::String::fromUTF8 (" supprimé(s)");
        theme::drawLed (g, { b.getX() + 18.0f, b.getCentreY() }, theme::amber, true, 8.0f);
        g.setColour (theme::amber);
        g.setFont (theme::body (13.0f));
        g.drawText (text, b.withTrimmedLeft (32.0f).withTrimmedRight (140.0f), juce::Justification::centredLeft, true);
    }
}
