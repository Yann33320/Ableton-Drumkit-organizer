#include "MainView.h"
#include "PluginProcessor.h"
#include "AppState.h"

namespace
{
    constexpr int sidebarWidth = 76;
    constexpr int headerHeight = 64;
    constexpr int bannerHeight = 40;

    // Icônes dessinées au trait, dans un carré de 20 px.
    void drawIcon (juce::Graphics& g, int page, juce::Rectangle<float> r, juce::Colour c)
    {
        juce::Path p;
        const auto x = r.getX(), y = r.getY();

        switch (page)
        {
            case 0: // Bibliothèque : dossier
                p.startNewSubPath (x + 1, y + 4);
                p.lineTo (x + 8, y + 4); p.lineTo (x + 10, y + 6); p.lineTo (x + 19, y + 6);
                p.lineTo (x + 19, y + 17); p.lineTo (x + 1, y + 17); p.closeSubPath();
                break;
            case 1: // Doublons : deux pads superposés
                p.addRoundedRectangle (x + 1, y + 1, 12, 12, 2);
                p.addRoundedRectangle (x + 7, y + 7, 12, 12, 2);
                break;
            case 2: // Tri : grille de pads
                for (int i = 0; i < 4; ++i)
                    p.addRoundedRectangle (x + 1 + (i % 2) * 10, y + 1 + (i / 2) * 10, 8, 8, 1.5f);
                break;
            case 3: // Carte : nuage de points
                for (auto [px, py] : { std::pair { 4, 5 }, { 9, 3 }, { 15, 6 }, { 6, 11 }, { 13, 12 }, { 3, 16 }, { 10, 17 }, { 17, 15 } })
                    p.addEllipse (x + (float) px - 1.5f, y + (float) py - 1.5f, 3.0f, 3.0f);
                break;
            case 4: // Journal : lignes
                for (int i = 0; i < 4; ++i)
                {
                    p.startNewSubPath (x + 1, y + 3 + i * 5);
                    p.lineTo (x + 19, y + 3 + i * 5);
                }
                break;
            default: // Réglages : curseurs de console
                for (int i = 0; i < 3; ++i)
                {
                    const auto lx = x + 3 + i * 7;
                    p.startNewSubPath (lx, y + 1);
                    p.lineTo (lx, y + 19);
                    p.addRectangle (lx - 2.5f, y + 4 + (float) ((i * 7) % 12), 5, 4);
                }
                break;
        }

        g.setColour (c);
        g.strokePath (p, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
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
    const auto disabled = false;
    auto r = getLocalBounds().toFloat();

    if (active)
    {
        g.setColour (theme::raised);
        g.fillRoundedRectangle (r.reduced (8.0f, 2.0f), theme::radius);
        g.setColour (theme::lime);
        g.fillRect (juce::Rectangle<float> (0.0f, r.getY() + 10.0f, 3.0f, r.getHeight() - 20.0f));
    }

    const auto colour = active ? theme::lime : (over ? theme::text : (disabled ? theme::textDim.withAlpha (0.5f) : theme::textDim));
    drawIcon (g, (int) page, juce::Rectangle<float> (20.0f, 20.0f).withCentre ({ r.getCentreX(), r.getY() + 20.0f }), colour);

    g.setFont (theme::body (10.5f));
    g.setColour (active ? theme::text : colour);
    g.drawText (getButtonText(), r.withTrimmedTop (34.0f).withHeight (14.0f), juce::Justification::centred);

    // Pastille LED : des groupes de doublons ou des sons du tri encore à vérifier.
    const auto toCheck = page == duplicates ? owner.state.countToCheck()
                       : page == sorting    ? owner.state.countUnsureInLibrary() : 0;
    if (toCheck > 0)
        theme::drawLed (g, { r.getCentreX() + 13.0f, r.getY() + 9.0f }, theme::amber, true, 6.0f);
}

//==============================================================================
MainView::MainView (PluginProcessor& p)
    : AudioProcessorEditor (p),
      state (p.getAppState()),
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
        { library, "Bibliothèque" }, { duplicates, "Doublons" }, { sorting, "Tri" }, { soundMap, "Carte" }, { journal, "Journal" }, { settings, "Réglages" } };

    for (auto& [page, label] : pages)
        addAndMakeVisible (nav.add (new NavButton (*this, page, juce::String::fromUTF8 (label))));

    theme::makePrimary (bannerButton);
    refreshButton.setTooltip (juce::String::fromUTF8 ("Relit seulement ce qui a changé dans vos dossiers"));
    refreshButton.onClick = [this] { state.refresh(); };
    bannerButton.onClick = [this] { state.refresh(); };
    addAndMakeVisible (refreshButton);
    addChildComponent (bannerButton);

    for (auto* page : std::initializer_list<juce::Component*> { &libraryPage, &duplicatesPage, &sortPage, &mapPage, &journalPage, &settingsPage })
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

    // Sans dossier, on commence par la Bibliothèque ; sinon par les Doublons.
    showPage (state.getSettings().folders.isEmpty() ? library : duplicates);

    setResizable (true, true);
    setResizeLimits (800, 520, 2400, 1600);
    setSize (1100, 700);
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
        case library:    return juce::String::fromUTF8 ("Bibliothèque");
        case duplicates: return "Doublons";
        case sorting:    return "Tri";
        case soundMap:   return "Carte";
        case journal:    return "Journal";
        case settings:   return juce::String::fromUTF8 ("Réglages");
        case numPages:   break;
    }
    return {};
}

void MainView::showPage (Page p)
{
    current = p;
    juce::Component* pages[] = { &libraryPage, &duplicatesPage, &sortPage, &mapPage, &journalPage, &settingsPage };

    for (int i = 0; i < numPages; ++i)
        pages[i]->setVisible (i == (int) p);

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
    if (showBanner != bannerButton.isVisible())
    {
        bannerButton.setVisible (showBanner);
        resized();
    }

    if (scanning && ! isTimerRunning())
        startTimerHz (12);

    for (auto* b : nav)
        b->repaint();
    repaint (header);
    repaint (banner);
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

    auto navArea = sidebar.withTrimmedTop (82);
    for (auto* b : nav)
    {
        b->setBounds (navArea.removeFromTop (60));
        navArea.removeFromTop (4);
    }

    header = r.removeFromTop (headerHeight);
    refreshButton.setBounds (header.reduced (20, 15).removeFromRight (120));

    banner = bannerButton.isVisible() ? r.removeFromTop (bannerHeight) : juce::Rectangle<int>();
    if (! banner.isEmpty())
        bannerButton.setBounds (banner.reduced (20, 6).removeFromRight (110));

    createPanel.setBounds (getLocalBounds());

    content = r;
    for (auto* page : std::initializer_list<juce::Component*> { &libraryPage, &duplicatesPage, &sortPage, &mapPage, &journalPage, &settingsPage })
        page->setBounds (content);
}

void MainView::paint (juce::Graphics& g)
{
    g.fillAll (theme::background);

    // Barre latérale.
    g.setColour (theme::panel.darker (0.25f));
    g.fillRect (sidebar);
    g.setColour (theme::border);
    g.fillRect (sidebar.withTrimmedLeft (sidebar.getWidth() - 1));
    theme::drawLogo (g, juce::Rectangle<float> (42.0f, 42.0f).withCentre ({ sidebarWidth * 0.5f, 38.0f }));

    // En-tête : titre de la page, état du scan.
    auto h = header.reduced (24, 0);
    g.setColour (theme::text);
    g.setFont (theme::title());
    g.drawText (pageTitle (current), h, juce::Justification::centredLeft);

    const auto titleWidth = juce::GlyphArrangement::getStringWidth (theme::title(), pageTitle (current));
    auto status = h.withTrimmedLeft ((int) titleWidth + 24).withTrimmedRight (140);
    const auto scanning = state.isScanning();
    const auto& progress = state.getProgress();

    if (scanning)
    {
        const auto phase = progress.phase.load();
        juce::String text = phase == 1 ? juce::String::fromUTF8 ("LECTURE DES DOSSIERS…")
                          : phase == 3 ? juce::String::fromUTF8 ("RECHERCHE DES DOUBLONS…")
                          : phase == 2 ? "ANALYSE  " + juce::String (progress.done.load()) + " / " + juce::String (progress.total.load())
                                       : juce::String::fromUTF8 ("CHARGEMENT…");
        theme::drawLedLabel (g, (float) status.getX(), (float) status.getCentreY(), theme::lime, text);
    }
    else if (auto r = state.getResults(); r != nullptr && ! r->sounds.empty())
    {
        auto line = juce::String (r->sounds.size()) + juce::String::fromUTF8 (" SONS  ·  ") + juce::String (state.countToCheck()) + juce::String::fromUTF8 (" GROUPES À VÉRIFIER");
        if (state.isBuilding())
            line = juce::String::fromUTF8 ("COPIE DE LA BIBLIOTHÈQUE  ") + juce::String (state.getBuildProgress().done.load()) + " / " + juce::String (state.getBuildProgress().total.load());
        theme::drawLedLabel (g, (float) status.getX(), (float) status.getCentreY(), theme::textDim, line, false);
    }

    g.setColour (theme::border);
    g.fillRect (header.getX(), header.getBottom() - 1, header.getWidth(), 1);

    // Barre de progression lime sous l'en-tête.
    if (scanning)
    {
        const auto bar = juce::Rectangle<float> ((float) header.getX(), (float) header.getBottom() - 2.0f, (float) header.getWidth(), 2.0f);
        g.setColour (theme::lime.withAlpha (0.15f));
        g.fillRect (bar);
        g.setColour (theme::lime);
        g.fillRect (bar.withWidth (bar.getWidth() * juce::jmax (0.02f, shownProgress)));
    }

    // Bannière ambre : les dossiers ont changé depuis le dernier scan.
    if (! banner.isEmpty())
    {
        g.setColour (theme::amber.withAlpha (0.12f));
        g.fillRect (banner);
        g.setColour (theme::amber.withAlpha (0.5f));
        g.fillRect (banner.getX(), banner.getBottom() - 1, banner.getWidth(), 1);

        const auto& c = state.getChanges();
        juce::String text = juce::String::fromUTF8 ("DES CHANGEMENTS ONT ÉTÉ DÉTECTÉS  ·  ")
                          + juce::String (c.added) + " nouveau(x), " + juce::String (c.modified) + juce::String::fromUTF8 (" modifié(s), ")
                          + juce::String (c.removed) + juce::String::fromUTF8 (" supprimé(s)");
        theme::drawLedLabel (g, (float) banner.getX() + 24.0f, (float) banner.getCentreY(), theme::amber, text);
    }
}
