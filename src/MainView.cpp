#include "MainView.h"
#include "PluginProcessor.h"
#include "AppState.h"

using namespace layout;

namespace
{
    // Texte de la fenêtre « Quoi de neuf » : à réécrire à chaque version.
    const char* const whatsNewTitle = "Quoi de neuf dans Twinless 3.3.1";
    const char* const whatsNewItems[] = {
        "Sons empilés : jusqu'à 3 couches par piste, chacune avec son volume, son pan, sa hauteur et son début. Clic droit sur la pastille de la piste, ou Maj + flèche sur la Carte.",
        "Grille ternaire (bouton « Ternaire » du séquenceur) : 3 cases par temps, la longueur et les coups s'adaptent. Voix à 1 (Mono) par défaut.",
        "Stop coupe le son tout de suite. Une note supprimée remet sa hauteur à zéro. Points de roulement et de hauteur plus gros, avec ‹ › au survol.",
        "Carte : le cercle suit le son écouté dans la liste ou la barre du bas (le son de départ reste marqué), le bouton dossier ouvre bien ce son, clic dans le vide = son le plus proche, recherche sans cercles blancs, nom du son plus gros, Échap désélectionne.",
        "Présélection : le marque-page de la barre du bas met un son de côté, la liste est dans l'onglet « Présél. » à droite. Arrivée douce sur le Globe.",
        "Tri : créez vos propres catégories (log drum, one shots…), renommez-les et changez leurs couleurs (clic droit sur un pad).",
        "Zoom de toute la fenêtre en bas à droite, avec un zoom par défaut. Nouveaux circuits de filtre : OTA (doux) et Comb (peigne)." };
}

//==============================================================================
// Onglets Carte / Séquenceur.
class Workspace::TabBar final : public juce::Component
{
public:
    explicit TabBar (Workspace& o) : owner (o) {}

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (theme::raised.withAlpha (0.7f));
        g.fillRoundedRectangle (r, 14.0f);
        const char* names[] = { "Carte", "Séquenceur" };
        for (int i = 0; i < 2; ++i)
        {
            auto t = r.withWidth (r.getWidth() / 2.0f).translated (r.getWidth() / 2.0f * (float) i, 0.0f).reduced (4.0f);
            const auto active = ! owner.libraryOpen && (int) owner.tab == i;
            if (active)
            {
                g.setColour (theme::text);
                g.fillRoundedRectangle (t, 11.0f);
            }
            g.setColour (active ? theme::background : (hover == i ? theme::text : theme::textDim));
            g.setFont (active ? theme::bold (14.0f) : theme::body (14.0f));
            g.drawText (juce::String::fromUTF8 (names[i]), t, juce::Justification::centred);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override   { const auto h = e.x < getWidth() / 2 ? 0 : 1; if (h != hover) { hover = h; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override     { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override   { owner.showTab (e.x < getWidth() / 2 ? Tab::map : Tab::sequencer); }

    Workspace& owner;
    int hover = -1;
};

//==============================================================================
// Tempo : glisser vers le haut / le bas (Maj : au centième), molette. Grisé quand Ableton le donne.
class Workspace::TempoBox final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit TempoBox (Workspace& o) : owner (o) {}

    bool fromHost() const   { return owner.kit.get().sync && owner.processor.getEngine().getHostBpm() > 0.0; }
    double shown() const    { return fromHost() ? owner.processor.getEngine().getHostBpm() : owner.kit.get().tempo; }

    void paint (juce::Graphics& g) override
    {
        g.setFont (theme::mono (19.0f));
        g.setColour (fromHost() ? theme::textDim : theme::text);
        g.drawText (juce::String (shown(), 2), getLocalBounds(), juce::Justification::centredLeft);
        setTooltip (fromHost() ? juce::String::fromUTF8 ("Tempo d'Ableton (synchro activée)")
                               : juce::String::fromUTF8 ("Tempo : glisser vers le haut ou le bas (Maj : précis), ou molette"));
    }

    void mouseDown (const juce::MouseEvent&) override
    {
        if (fromHost())
            return;
        start = owner.kit.get().tempo;
        owner.kit.beginGesture();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (fromHost())
            return;
        const auto step = e.mods.isShiftDown() ? 0.01 : 0.5;
        const auto v = juce::jlimit (20.0, 400.0, start - e.getDistanceFromDragStartY() * step);
        owner.kit.editQuiet ([v] (dko::Kit& k) { k.tempo = std::round (v * 100.0) / 100.0; });
    }

    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        if (fromHost())
            return;
        const auto v = juce::jlimit (20.0, 400.0, std::round (owner.kit.get().tempo + (w.deltaY > 0 ? 1.0 : -1.0)));
        owner.kit.edit ([v] (dko::Kit& k) { k.tempo = v; });
    }

    Workspace& owner;
    double start = 120.0;
};

//==============================================================================
class Workspace::SyncSwitch final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit SyncSwitch (Workspace& o) : owner (o)
    {
        setTooltip (juce::String::fromUTF8 ("Synchro Ableton : suit le tempo et la lecture d'Ableton"));
    }

    void paint (juce::Graphics& g) override
    {
        const auto on = owner.kit.get().sync;
        auto r = getLocalBounds().toFloat();
        auto sw = r.removeFromLeft (38.0f).withSizeKeepingCentre (38.0f, 22.0f);
        g.setColour (on ? theme::accent : theme::raised.brighter (0.1f));
        g.fillRoundedRectangle (sw, 11.0f);
        g.setColour (theme::text);
        g.fillEllipse (juce::Rectangle<float> (16.0f, 16.0f).withCentre ({ on ? sw.getRight() - 11.0f : sw.getX() + 11.0f, sw.getCentreY() }));
        g.setFont (theme::body (13.0f));
        g.setColour (on ? theme::text : theme::textDim);
        g.drawText ("Synchro Ableton", r.withTrimmedLeft (8.0f), juce::Justification::centredLeft);
    }

    void mouseDown (const juce::MouseEvent&) override
    {
        owner.kit.edit ([] (dko::Kit& k) { k.sync = ! k.sync; });
    }

    Workspace& owner;
};

//==============================================================================
class Workspace::LibraryButton final : public juce::Button
{
public:
    explicit LibraryButton (Workspace& o) : juce::Button (juce::String::fromUTF8 ("Bibliothèque")), owner (o)
    {
        setTooltip (juce::String::fromUTF8 ("Bibliothèque : vue d'ensemble, dossiers, doublons, tri, journal"));
    }

    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        const auto on = owner.libraryOpen;
        g.setColour (on ? theme::text : (over ? theme::raised.brighter (0.1f) : theme::raised));
        g.fillRoundedRectangle (r, 14.0f);
        g.setColour (on ? juce::Colours::transparentBlack : theme::text.withAlpha (0.07f));
        g.drawRoundedRectangle (r, 14.0f, 1.0f);

        auto in = r.reduced (14.0f, 0.0f);
        theme::drawIcon (g, 13, in.removeFromLeft (18.0f).withSizeKeepingCentre (18.0f, 18.0f), on ? theme::background : theme::text, 1.8f);
        in.removeFromLeft (8.0f);

        const auto count = owner.state.countToCheck();
        if (count > 0)
        {
            const auto text = juce::String (count);
            g.setFont (theme::bold (11.5f));
            const auto w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text) + 14.0f;
            const auto pill = in.removeFromRight (w).withSizeKeepingCentre (w, 20.0f);
            g.setColour (theme::accent);
            g.fillRoundedRectangle (pill, 10.0f);
            g.setColour (theme::text);
            g.drawText (text, pill, juce::Justification::centred);
            in.removeFromRight (6.0f);
        }

        g.setColour (on ? theme::background : theme::text);
        g.setFont (theme::bold (14.0f));
        g.drawText (getButtonText(), in, juce::Justification::centredLeft);
    }

    Workspace& owner;
};

//==============================================================================
// Écran de chargement : logo, nom, petite barre qui se remplit, puis fondu.
class Workspace::Splash final : public juce::Component, private juce::Timer
{
public:
    explicit Splash (bool quick) : duration (quick ? 0.25 : 1.3)
    {
        startTime = juce::Time::getMillisecondCounterHiRes() / 1000.0;
        setInterceptsMouseClicks (true, false);
        startTimerHz (60);
    }

    std::function<void()> onFinished;

    float progress() const   { return (float) ((juce::Time::getMillisecondCounterHiRes() / 1000.0 - startTime) / duration); }

    void timerCallback() override
    {
        const auto p = progress();
        setAlpha (p < 1.0f ? 1.0f : juce::jmax (0.0f, 1.0f - (p - 1.0f) * 4.0f));
        repaint();
        if (p >= 1.25f)
        {
            stopTimer();
            if (onFinished)
                juce::MessageManager::callAsync (onFinished);
        }
    }

    void mouseDown (const juce::MouseEvent&) override   { startTime -= duration; }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour (theme::background);
        g.fillRect (r);

        // Halo bleu → lime derrière le logo.
        const auto c = r.getCentre().translated (0.0f, -30.0f);
        g.setGradientFill (juce::ColourGradient (theme::accent.withAlpha (0.22f), c.x, c.y, theme::background.withAlpha (0.0f), c.x + 420.0f, c.y, true));
        g.fillEllipse (juce::Rectangle<float> (840.0f, 840.0f).withCentre (c));

        const auto p = juce::jlimit (0.0f, 1.0f, progress());
        const auto ease = 1.0f - std::pow (1.0f - p, 3.0f);
        const auto logo = juce::Rectangle<float> (84.0f, 84.0f).withCentre (c.translated (0.0f, -40.0f + 10.0f * (1.0f - ease)));
        theme::drawLogo (g, logo);

        g.setColour (theme::text.withAlpha (juce::jmin (1.0f, p * 2.0f)));
        g.setFont (theme::bold (34.0f).withExtraKerningFactor (0.18f));
        g.drawText ("TWINLESS", juce::Rectangle<float> (0.0f, logo.getBottom() + 24.0f, r.getWidth(), 44.0f), juce::Justification::centred);
        g.setFont (theme::body (13.0f));
        g.setColour (theme::textDim);
        g.drawText (juce::String::fromUTF8 ("Chaque son, une seule fois."), juce::Rectangle<float> (0.0f, logo.getBottom() + 68.0f, r.getWidth(), 22.0f), juce::Justification::centred);

        const auto bar = juce::Rectangle<float> (220.0f, 3.0f).withCentre ({ c.x, logo.getBottom() + 118.0f });
        g.setColour (theme::raised);
        g.fillRoundedRectangle (bar, 1.5f);
        g.setGradientFill (theme::mainGradient (bar));
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * ease), 1.5f);

        g.setFont (theme::mono (11.0f));
        g.setColour (theme::textFaint);
        g.drawText ("v" + juce::String (JucePlugin_VersionString), juce::Rectangle<float> (0.0f, r.getBottom() - 46.0f, r.getWidth(), 20.0f), juce::Justification::centred);
    }

    double duration, startTime;
};

//==============================================================================
// Fenêtre « Quoi de neuf » : à la première ouverture après une mise à jour, et depuis Réglages.
class Workspace::WhatsNew final : public juce::Component
{
public:
    WhatsNew()
    {
        theme::makePrimary (closeButton);
        closeButton.onClick = [this] { if (onClose) onClose(); };
        addAndMakeVisible (closeButton);
    }

    std::function<void()> onClose;

    juce::Rectangle<int> card() const   { return getLocalBounds().withSizeKeepingCentre (760, 640); }

    void resized() override
    {
        closeButton.setBounds (card().reduced (36, 28).removeFromBottom (44).removeFromRight (160));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! card().contains (e.getPosition()) && onClose)
            onClose();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.6f));
        const auto c = card().toFloat();
        g.setColour (theme::background);
        g.fillRoundedRectangle (c, theme::mediaRadius);
        g.setColour (theme::text.withAlpha (0.08f));
        g.drawRoundedRectangle (c.reduced (0.5f), theme::mediaRadius, 1.0f);

        // Bandeau en dégradé en haut de la carte.
        auto top = c.withHeight (6.0f).reduced (36.0f, 0.0f).translated (0.0f, 26.0f);
        g.setGradientFill (theme::mainGradient (top));
        g.fillRoundedRectangle (top.withWidth (80.0f), 3.0f);

        auto in = c.reduced (36.0f, 28.0f).withTrimmedTop (18.0f);
        g.setFont (theme::label());
        g.setColour (theme::accent.brighter (0.3f));
        g.drawText (juce::String::fromUTF8 ("NOUVELLE VERSION  ·  v") + juce::String (JucePlugin_VersionString), in.removeFromTop (20.0f), juce::Justification::centredLeft);
        g.setFont (theme::title (26.0f));
        g.setColour (theme::text);
        g.drawText (juce::String::fromUTF8 (whatsNewTitle), in.removeFromTop (40.0f), juce::Justification::centredLeft);
        in.removeFromTop (10.0f);
        in.removeFromBottom (56.0f);

        g.setFont (theme::body (12.5f));
        for (auto* item : whatsNewItems)
        {
            const auto text = juce::String::fromUTF8 (item);
            juce::GlyphArrangement ga;
            ga.addFittedText (g.getCurrentFont(), text, 0.0f, 0.0f, in.getWidth() - 22.0f, 200.0f, juce::Justification::topLeft, 4, 1.0f);
            const auto h = juce::jmax (18.0f, ga.getBoundingBox (0, -1, true).getHeight() + 8.0f);
            auto line = in.removeFromTop (h);
            theme::drawLed (g, { line.getX() + 4.0f, line.getY() + 8.0f }, theme::accent, true, 6.0f);
            g.setColour (theme::text.withAlpha (0.9f));
            g.drawFittedText (text, line.withTrimmedLeft (22.0f).toNearestInt(), juce::Justification::topLeft, 4, 1.0f);
        }
    }

    juce::TextButton closeButton { "C'est parti" };
};

//==============================================================================
// Aide au survol (3.2.1), fixe en bas à gauche comme la « Vue d'aide » d'Ableton : quand la souris
// passe sur un bouton, un réglage ou une zone, une explication courte s'affiche. Aucun clic.
class Workspace::HelpPanel final : public juce::Component, private juce::Timer
{
public:
    static constexpr int height = 112;

    HelpPanel()
    {
        setInterceptsMouseClicks (false, false);
        startTimerHz (12);
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (theme::background);
        g.fillRect (r);
        theme::drawLine (g, r.withHeight (1.0f));
        auto in = r.reduced (18.0f, 12.0f);

        g.setFont (theme::label());
        g.setColour (theme::accent);
        g.drawText ("AIDE", in.removeFromTop (14.0f), juce::Justification::centredLeft);
        in.removeFromTop (4.0f);

        if (text.isEmpty())
        {
            g.setFont (theme::body (11.5f));
            g.setColour (theme::textFaint);
            g.drawFittedText (juce::String::fromUTF8 ("Survolez un bouton ou un réglage : son rôle s'affiche ici."),
                              in.toNearestInt(), juce::Justification::topLeft, 3, 1.0f);
            return;
        }
        if (title.isNotEmpty())
        {
            g.setFont (theme::bold (12.5f));
            g.setColour (theme::text);
            g.drawText (title, in.removeFromTop (18.0f), juce::Justification::centredLeft, true);
        }
        g.setFont (theme::body (11.5f));
        g.setColour (theme::textDim);
        g.drawFittedText (text, in.toNearestInt(), juce::Justification::topLeft, title.isNotEmpty() ? 4 : 5, 1.0f);
    }

private:
    void timerCallback() override
    {
        auto* under = juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse();
        juce::String newTitle, newText;
        for (auto* c = under; c != nullptr; c = c->getParentComponent())
            if (auto* client = dynamic_cast<juce::TooltipClient*> (c))
            {
                const auto t = client->getTooltip();
                if (t.isEmpty())
                    continue;
                newText = t;
                if (auto* b = dynamic_cast<juce::Button*> (c))
                    newTitle = b->getButtonText();
                break;
            }
        // On garde le dernier texte un instant quand la souris passe dans un espace vide.
        if (newText.isEmpty() && under != nullptr && getTopLevelComponent() != under->getTopLevelComponent())
            return;
        if (newText != text || newTitle != title)
        {
            text = newText;
            title = newTitle;
            repaint();
        }
    }

    juce::String title, text;
};

// Bas de la Carte : la ligne complète de la piste qui vient de recevoir un son.
class Workspace::Dock final : public juce::Component
{
public:
    static constexpr int height = 36 + rowHeight + 6;

    Dock (KitModel& k) : kit (k)
    {
        closeButton.setTooltip ("Fermer");
        addAndMakeVisible (closeButton);
    }

    void resized() override
    {
        closeButton.setBounds (getWidth() - 40, 6, 26, 26);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::background);
        theme::drawLine (g, getLocalBounds().toFloat().removeFromTop (1.0f));
        const auto& tracks = kit.get().tracks;
        const auto name = juce::isPositiveAndBelow (track, (int) tracks.size()) ? tracks[(size_t) track].name : juce::String();
        g.setFont (theme::label());
        g.setColour (theme::textDim);
        g.drawText (juce::String::fromUTF8 ("SÉQUENCEUR  ·  ") + name.toUpperCase(), juce::Rectangle<int> (20, 8, getWidth() - 80, 20), juce::Justification::centredLeft);
    }

    KitModel& kit;
    int track = -1;
    widgets::IconButton closeButton { 22 };
};

//==============================================================================
Workspace::Workspace (PluginProcessor& p)
    : processor (p),
      state (p.getAppState()),
      kit (p.getKit()),
      column (p.getKit(), p.getEngine(), p.getAppState()),
      mapPage (p.getAppState()),
      sequencerPage (p, column),
      library (p.getAppState()),
      createPanel (p.getAppState())
{
    setWantsKeyboardFocus (true);
    setOpaque (true);

    tabs = std::make_unique<TabBar> (*this);
    tempo = std::make_unique<TempoBox> (*this);
    syncSwitch = std::make_unique<SyncSwitch> (*this);
    libraryButton = std::make_unique<LibraryButton> (*this);

    addAndMakeVisible (*tabs);
    addAndMakeVisible (*tempo);
    addAndMakeVisible (*syncSwitch);
    addAndMakeVisible (*libraryButton);

    playButton.activeColour = theme::accent;
    playButton.iconScale = 0.5f;
    playButton.setTooltip ("Lecture / arrêt (Espace)");
    playButton.onClick = [this] { togglePlay(); };
    searchButton.setTooltip ("Rechercher un son sur la carte");
    searchButton.onClick = [this] { showTab (Tab::map); mapPage.focusSearch(); };
    settingsButton.setTooltip (juce::String::fromUTF8 ("Réglages"));
    settingsButton.onClick = [this] { openLibrary (LibrarySpace::settings); };
    libraryButton->onClick = [this] { if (libraryOpen) closeLibrary(); else openLibrary (library.currentPage() == LibrarySpace::settings ? LibrarySpace::home : library.currentPage()); };

    for (auto* b : { &kitName, &loadButton, &saveButton })
    {
        b->getProperties().set ("style", "link");
        addAndMakeVisible (b);
    }
    kitName.setTooltip ("Nom du kit (clic : renommer)");
    kitName.onClick = [this] { renameKit(); };
    loadButton.setTooltip (juce::String::fromUTF8 ("Charger un kit .twinless (Ctrl/Cmd+O)"));
    loadButton.onClick = [this] { loadKit(); };
    saveButton.setTooltip (juce::String::fromUTF8 ("Enregistrer le kit dans un fichier .twinless (Ctrl/Cmd+S)"));
    saveButton.onClick = [this] { saveKit(); };

    for (auto* c : std::initializer_list<juce::Component*> { &playButton, &searchButton, &settingsButton, &column, &mapPage, &sequencerPage })
        addAndMakeVisible (c);
    addChildComponent (library);
    addChildComponent (createPanel);

    // Colonne ↔ Carte : flèches à la couleur du son choisi, clic = son sur la piste.
    mapPage.setKitModel (&kit);
    mapPage.onSelectionColour = [this] (juce::Colour c) { column.setArrowColour (c); };
    column.onAssign = [this] (int track) { mapPage.assignToTrack (track); };
    mapPage.onAssigned = [this] (int track) { showDock (track); };
    column.onTrackSettings = [this] (int track) { openTrackSettings (track); };
    column.onLayers = [this] (int track) { openLayers (track); };
    column.onLayer = [this] (int track) { mapPage.layerOnTrack (track); };
    column.onMutate = [this] (int track, bool wholeKit) { openMutation (track, wholeKit); };
    column.onHotSwap = [this] (int track)
    {
        mapPage.setHotSwapTrack (track);
        if (track >= 0)
            showTab (Tab::map);
    };
    column.onScrolled = [this] { sequencerPage.syncScroll(); };

    createPanel.onClose = [this] { repaint(); };
    state.onCreateLibraryRequested = [this]
    {
        createPanel.setBounds (getLocalBounds().withTrimmedTop (topBarHeight));
        createPanel.open();
    };
    state.onShowOnMapRequested = [this] (int sound)
    {
        closeLibrary();
        showTab (Tab::map);
        mapPage.focusSound (sound);
    };

    library.getSettingsPage().onWhatsNew = [this] { showWhatsNew(); };
    sequencerPage.onEditSound = [this] (int t) { openSampleEditor (t); };

    // Zoom de la fenêtre : liste en bas à droite ; la dernière ligne garde le zoom choisi par défaut.
    for (int pct : { 75, 90, 100, 110, 125, 150, 175, 200 })
        zoomBox.addItem (juce::String (pct) + " %", pct);
    zoomBox.addSeparator();
    zoomBox.addItem (juce::String::fromUTF8 ("Ouvrir toujours à ce zoom"), 1000);
    zoomBox.addItem (juce::String::fromUTF8 ("Oublier le zoom par défaut"), 1001);
    zoomBox.setTooltip (juce::String::fromUTF8 ("Zoom de toute la fenêtre · « Ouvrir toujours à ce zoom » : la fenêtre s'ouvre à cette taille dans chaque projet"));
    zoomBox.onChange = [this]
    {
        const auto id = zoomBox.getSelectedId();
        const auto shown = zoomBox.getProperties()["zoom"];
        const auto current = shown.isVoid() ? 1.0f : (float) (double) shown;
        if (id == 1000)
            state.setDefaultZoom (current);
        else if (id == 1001)
            state.setDefaultZoom (0.0f);
        else if (id > 0 && onZoom)
            onZoom ((float) id / 100.0f);
        showZoom (current);
        if (id >= 1000)
            showZoom (current);
    };
    addAndMakeVisible (zoomBox);

    kit.addChangeListener (this);
    state.addChangeListener (this);
    state.windowOpened();
    help = std::make_unique<HelpPanel>();
    addAndMakeVisible (*help);
    releaseKeyboard (*this);

    showTab (Tab::map);

    // Premier lancement (aucun dossier) : on commence par la Bibliothèque.
    if (state.getSettings().folders.isEmpty())
        openLibrary (LibrarySpace::home);

    // Écran de chargement, puis « Quoi de neuf » si la version vient de changer.
    const auto version = juce::String (JucePlugin_VersionString);
    const auto newVersion = state.getSettings().lastSeenVersion != version;
    splash = std::make_unique<Splash> (state.getSettings().reduceAnimations);
    splash->onFinished = [this, newVersion, version]
    {
        splash.reset();
        if (newVersion)
        {
            state.setLastSeenVersion (version);
            showWhatsNew();
        }
        grabKeyboardFocus();
    };
    addAndMakeVisible (*splash);

    changeListenerCallback (nullptr);
    startTimerHz (20);
}

Workspace::~Workspace()
{
    sequencerPage.closePluginWindows();
    state.onCreateLibraryRequested = nullptr;
    state.onShowOnMapRequested = nullptr;
    kit.removeChangeListener (this);
    state.removeChangeListener (this);
    state.stop();
}

void Workspace::showTab (Tab t)
{
    tab = t;
    closeLibrary();
    mapPage.setVisible (t == Tab::map);
    sequencerPage.setVisible (t == Tab::sequencer);
    if (t == Tab::sequencer && dock != nullptr)
        hideDock();
    column.setMode (t == Tab::map ? TrackColumn::Mode::map : TrackColumn::Mode::sequencer);
    tabs->repaint();
    if (t == Tab::map)
        mapPage.grabKeyboardFocus();
    else
        grabKeyboardFocus();
}

void Workspace::openLibrary (LibrarySpace::Page page)
{
    libraryOpen = true;
    library.showPage (page);
    library.setVisible (true);
    library.toFront (false);
    if (splash != nullptr) splash->toFront (false);
    if (whatsNew != nullptr) whatsNew->toFront (false);
    column.setVisible (false);
    mapPage.setVisible (false);
    if (dock != nullptr) dock->setVisible (false);
    sequencerPage.setVisible (false);
    tabs->repaint();
    libraryButton->repaint();
    resized();
}

void Workspace::closeLibrary()
{
    if (! libraryOpen)
        return;
    libraryOpen = false;
    library.setVisible (false);
    column.setVisible (true);
    mapPage.setVisible (tab == Tab::map);
    if (dock != nullptr) dock->setVisible (tab == Tab::map);
    sequencerPage.setVisible (tab == Tab::sequencer);
    tabs->repaint();
    libraryButton->repaint();
    resized();
}

void Workspace::showWhatsNew()
{
    whatsNew = std::make_unique<WhatsNew>();
    whatsNew->onClose = [safe = juce::Component::SafePointer<Workspace> (this)] { juce::MessageManager::callAsync ([safe] { if (safe) { safe->whatsNew.reset(); safe->grabKeyboardFocus(); } }); };
    addAndMakeVisible (*whatsNew);
    whatsNew->setBounds (getLocalBounds());
}

void Workspace::openSampleEditor (int track)
{
    if (! juce::isPositiveAndBelow (track, (int) kit.get().tracks.size()))
        return;
    sampleEditor = std::make_unique<SampleEditor> (kit, processor.getEngine(), state, track);
    sampleEditor->onClose = [safe = juce::Component::SafePointer<Workspace> (this)] { juce::MessageManager::callAsync ([safe] { if (safe) { safe->sampleEditor.reset(); safe->grabKeyboardFocus(); } }); };
    addAndMakeVisible (*sampleEditor);
    releaseKeyboard (*sampleEditor);
    sampleEditor->setBounds (getLocalBounds());
    sampleEditor->grabKeyboardFocus();
}

void Workspace::openMutation (int track, bool wholeKit)
{
    if (! juce::isPositiveAndBelow (track, (int) kit.get().tracks.size()))
        return;
    mutation = std::make_unique<MutationWindow> (kit, processor.getEngine(), track);
    mutation->onClose = [safe = juce::Component::SafePointer<Workspace> (this)] { juce::MessageManager::callAsync ([safe] { if (safe) { safe->mutation.reset(); safe->grabKeyboardFocus(); } }); };
    addAndMakeVisible (*mutation);
    releaseKeyboard (*mutation);
    mutation->setBounds (getLocalBounds());
    mutation->grabKeyboardFocus();
    if (wholeKit)
        mutation->showWholeKit();
}

void Workspace::openTrackSettings (int track)
{
    if (! juce::isPositiveAndBelow (track, (int) kit.get().tracks.size()))
        return;
    trackSettings = std::make_unique<TrackSettings> (kit, track);
    trackSettings->onClose = [safe = juce::Component::SafePointer<Workspace> (this)] { juce::MessageManager::callAsync ([safe] { if (safe) { safe->trackSettings.reset(); safe->grabKeyboardFocus(); } }); };
    trackSettings->onMutate = [safe = juce::Component::SafePointer<Workspace> (this)] (int t)
    {
        juce::MessageManager::callAsync ([safe, t] { if (safe) { safe->trackSettings.reset(); safe->openMutation (t); } });
    };
    trackSettings->onEditSound = [safe = juce::Component::SafePointer<Workspace> (this)] (int t)
    {
        juce::MessageManager::callAsync ([safe, t] { if (safe) { safe->trackSettings.reset(); safe->openSampleEditor (t); } });
    };
    addAndMakeVisible (*trackSettings);
    releaseKeyboard (*trackSettings);
    trackSettings->setBounds (getLocalBounds());
    trackSettings->grabKeyboardFocus();
}

void Workspace::showZoom (float z)
{
    zoomBox.getProperties().set ("zoom", (double) z);
    const auto pct = juce::roundToInt (z * 100.0f);
    const auto isDefault = state.getSettings().defaultZoom > 0.0f && juce::roundToInt (state.getSettings().defaultZoom * 100.0f) == pct;
    zoomBox.setText (juce::String (pct) + " %" + (isDefault ? juce::String::fromUTF8 ("  ★") : juce::String()), juce::dontSendNotification);
}

void Workspace::openLayers (int track)
{
    if (! juce::isPositiveAndBelow (track, (int) kit.get().tracks.size()))
        return;
    layersWindow = std::make_unique<LayersWindow> (kit, processor.getEngine(), track);
    layersWindow->onClose = [safe = juce::Component::SafePointer<Workspace> (this)] { juce::MessageManager::callAsync ([safe] { if (safe) { safe->layersWindow.reset(); safe->grabKeyboardFocus(); } }); };
    layersWindow->getMapSound = [this] { return mapPage.currentSound(); };
    addAndMakeVisible (*layersWindow);
    releaseKeyboard (*layersWindow);
    layersWindow->setBounds (getLocalBounds());
    layersWindow->grabKeyboardFocus();
}

void Workspace::showDock (int track)
{
    if (dock == nullptr)
    {
        dock = std::make_unique<Dock> (kit);
        dock->closeButton.onClick = [safe = juce::Component::SafePointer<Workspace> (this)] { juce::MessageManager::callAsync ([safe] { if (safe) safe->hideDock(); }); };
        addAndMakeVisible (*dock);
    }
    dock->track = track;
    dock->setVisible (tab == Tab::map && ! libraryOpen);
    resized();
}

void Workspace::hideDock()
{
    sequencerPage.hideDockRow();
    dock.reset();
    resized();
}

void Workspace::changeListenerCallback (juce::ChangeBroadcaster*)
{
    kitName.setButtonText (kit.get().name);
    libraryButton->repaint();
    syncSwitch->repaint();
    tempo->repaint();
    resized();
}

void Workspace::timerCallback()
{
    const auto running = processor.getEngine().isRunning();
    if (playButton.getToggleState() != running)
    {
        playButton.setToggleState (running, juce::dontSendNotification);
        playButton.icon = running ? 9 : 8;
        playButton.repaint();
    }
    tempo->repaint();
}

void Workspace::togglePlay()
{
    // Une seule lecture : si quelque chose joue (lecture interne ou Ableton suivi), Stop ; sinon Play.
    auto& engine = processor.getEngine();
    engine.setInternalPlaying (! engine.isRunning());
}

// Boutons, glissières, menus : ne gardent jamais le clavier (sinon Espace les « clique »
// au lieu de lancer ou d'arrêter la lecture). Les champs de texte gardent le clavier.
void Workspace::releaseKeyboard (juce::Component& c)
{
    if (dynamic_cast<juce::TextEditor*> (&c) == nullptr && &c != this)
        c.setWantsKeyboardFocus (dynamic_cast<SampleEditor*> (&c) != nullptr || dynamic_cast<MutationWindow*> (&c) != nullptr
                                 || dynamic_cast<TrackSettings*> (&c) != nullptr || dynamic_cast<LayersWindow*> (&c) != nullptr);
    for (auto* child : c.getChildren())
        releaseKeyboard (*child);
}

//==============================================================================
void Workspace::resized()
{
    auto r = getLocalBounds();
    topBar = r.removeFromTop (topBarHeight);

    // Barre du haut : tout est centré sur la même ligne (alignements vérifiés).
    auto t = topBar.reduced (24, 0);
    const auto cy = topBar.getCentreY();
    t.removeFromLeft (columnWidth - 24 + 12);
    tabs->setBounds (t.removeFromLeft (250).withSizeKeepingCentre (250, 44));
    t.removeFromLeft (18);
    playButton.setBounds (t.removeFromLeft (44).withSizeKeepingCentre (44, 44));
    t.removeFromLeft (14);
    tempo->setBounds (t.removeFromLeft (84).withY (cy - 15).withHeight (30));
    t.removeFromLeft (6);
    syncSwitch->setBounds (t.removeFromLeft (172).withY (cy - 15).withHeight (30));

    settingsButton.setBounds (t.removeFromRight (40).withSizeKeepingCentre (40, 40));
    t.removeFromRight (10);
    libraryButton->setBounds (t.removeFromRight (196).withSizeKeepingCentre (196, 44));
    t.removeFromRight (10);
    searchButton.setBounds (t.removeFromRight (40).withSizeKeepingCentre (40, 40));
    t.removeFromRight (14);

    // Kit : « Kit  Nom  ·  Charger  Enregistrer » dans une pastille.
    kitArea = t.removeFromRight (juce::jmin (t.getWidth(), 360)).withSizeKeepingCentre (juce::jmin (t.getWidth(), 360), 44);
    auto k = kitArea.reduced (12, 0);
    k.removeFromLeft (30);
    saveButton.setBounds (k.removeFromRight (90));
    loadButton.setBounds (k.removeFromRight (70));
    kitName.setBounds (k);

    {
        auto col = r.removeFromLeft (columnWidth + stripWidth);
        column.setBounds (col.withTrimmedBottom (HelpPanel::height));
    }
    sequencerPage.setBounds (r);
    if (dock != nullptr && ! juce::isPositiveAndBelow (dock->track, (int) kit.get().tracks.size()))
    {
        sequencerPage.hideDockRow();
        dock.reset();
    }
    if (dock != nullptr)
    {
        const auto d = r.removeFromBottom (Dock::height);
        dock->setBounds (d);
        sequencerPage.showDockRow (*dock, dock->track, { 0, 36, d.getWidth(), rowHeight });
    }
    mapPage.setBounds (r);
    library.reservedBottom = HelpPanel::height;
    library.setBounds (getLocalBounds().withTrimmedTop (topBarHeight));
    if (help != nullptr)
    {
        help->setBounds (0, getHeight() - HelpPanel::height, libraryOpen ? LibrarySpace::sidebarWidth : columnWidth + stripWidth, HelpPanel::height);
        if (sampleEditor == nullptr && trackSettings == nullptr && layersWindow == nullptr && mutation == nullptr && whatsNew == nullptr && splash == nullptr && ! createPanel.isVisible())
            help->toFront (false);
    }
    if (createPanel.isVisible())
        createPanel.setBounds (getLocalBounds().withTrimmedTop (topBarHeight));
    if (splash != nullptr)
        splash->setBounds (getLocalBounds());
    if (whatsNew != nullptr)
        whatsNew->setBounds (getLocalBounds());
    if (sampleEditor != nullptr)
        sampleEditor->setBounds (getLocalBounds());
    if (trackSettings != nullptr)
        trackSettings->setBounds (getLocalBounds());
    if (layersWindow != nullptr)
        layersWindow->setBounds (getLocalBounds());
    zoomBox.setBounds (getWidth() - 96 - 8, getHeight() - 24 - 5, 96, 24);
    zoomBox.toFront (false);
    if (mutation != nullptr)
        mutation->setBounds (getLocalBounds());
}

void Workspace::paint (juce::Graphics& g)
{
    g.fillAll (theme::background);
    theme::drawLine (g, topBar.toFloat().removeFromBottom (1.0f));

    const auto logo = juce::Rectangle<float> (24.0f, (float) topBar.getCentreY() - 17.0f, 34.0f, 34.0f);
    theme::drawLogo (g, logo);
    g.setColour (theme::text);
    g.setFont (theme::bold (17.0f).withExtraKerningFactor (0.12f));
    const auto nameArea = juce::Rectangle<float> (logo.getRight() + 12.0f, logo.getY(), 160.0f, logo.getHeight());
    g.drawText ("TWINLESS", nameArea, juce::Justification::centredLeft);
    // Numéro de version, en petit et fin, juste à côté du nom.
    const auto nameWidth = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), "TWINLESS");
    g.setFont (theme::body (11.0f));
    g.setColour (theme::textFaint);
    g.drawText ("v" + juce::String (JucePlugin_VersionString), nameArea.withTrimmedLeft (nameWidth + 8.0f).translated (0.0f, 2.0f),
                juce::Justification::centredLeft);

    // Pastille du kit.
    const auto ka = kitArea.toFloat();
    g.setColour (theme::raised.withAlpha (0.7f));
    g.fillRoundedRectangle (ka, 14.0f);
    g.setFont (theme::body (13.0f));
    g.setColour (theme::textDim);
    g.drawText ("Kit", ka.withTrimmedLeft (14.0f).withWidth (30.0f), juce::Justification::centredLeft);
}

void Workspace::mouseDown (const juce::MouseEvent&)
{
    grabKeyboardFocus();
}

//==============================================================================
bool Workspace::keyPressed (const juce::KeyPress& key)
{
    const auto cmd = key.getModifiers().isCommandDown();
    const auto shift = key.getModifiers().isShiftDown();
    const auto code = key.getKeyCode();
    const auto ch = juce::CharacterFunctions::toLowerCase (key.getTextCharacter());

    if (cmd && (ch == 'z' || code == 'Z'))
    {
        if (shift) kit.redo(); else kit.undo();
        return true;
    }
    if (cmd && (ch == 'y' || code == 'Y'))  { kit.redo(); return true; }
    if (cmd && (ch == 's' || code == 'S'))  { saveKit(); return true; }
    if (cmd && (ch == 'o' || code == 'O'))  { loadKit(); return true; }
    if (cmd && (ch == 'c' || code == 'C'))  { copyPattern(); return true; }
    if (cmd && (ch == 'v' || code == 'V'))  { pastePattern(); return true; }
    if (cmd && (ch == 'd' || code == 'D'))
    {
        const auto t = kit.getSelectedTrack();
        if (juce::isPositiveAndBelow (t, (int) kit.get().tracks.size()) && (int) kit.get().tracks.size() < dko::Kit::maxTracks)
        {
            kit.edit ([t] (dko::Kit& k)
            {
                auto copy = k.tracks[(size_t) t];
                copy.id = k.nextId++;
                copy.name += " (copie)";
                copy.solo = false;
                k.tracks.insert (k.tracks.begin() + t + 1, copy);
            });
            kit.selectTrack (t + 1);
            column.scrollToTrack (t + 1);
        }
        return true;
    }
    if (cmd && (ch == 'a' || code == 'A'))
    {
        // Tout sélectionner = remplir toutes les cases de la piste choisie dans le pattern affiché.
        const auto t = kit.getSelectedTrack();
        if (! libraryOpen && tab == Tab::sequencer && juce::isPositiveAndBelow (t, (int) kit.get().tracks.size()))
            kit.edit ([t] (dko::Kit& k)
            {
                auto& s = k.tracks[(size_t) t].steps[(size_t) k.editPattern];
                for (int i = 0; i < k.patterns[(size_t) k.editPattern].length; ++i)
                    if (s[(size_t) i] <= 0.0f) s[(size_t) i] = 1.0f;
            });
        return true;
    }

    if (code == juce::KeyPress::escapeKey)
    {
        if (whatsNew != nullptr) { whatsNew.reset(); return true; }
        if (libraryOpen)         { closeLibrary(); return true; }
        // 3.3.1 : sur la Carte, Échap enlève le son choisi (la recherche, elle, se quitte d'abord).
        if (tab == Tab::map)     return mapPage.deselect();
        return false;
    }

    // Espace = Play / Stop, le même partout (3.1.2). Dans Ableton avec la synchro : la touche est
    // laissée à Ableton (une seule lecture, celle d'Ableton, que le plugin suit).
    if (code == juce::KeyPress::spaceKey)
    {
        if (! juce::JUCEApplicationBase::isStandaloneApp() && kit.get().sync)
            return false;
        togglePlay();
        return true;
    }

    if (libraryOpen)
        return false;

    if (code == juce::KeyPress::tabKey)    { showTab (tab == Tab::map ? Tab::sequencer : Tab::map); return true; }

    if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey)
    {
        const auto t = kit.getSelectedTrack() + (code == juce::KeyPress::upKey ? -1 : 1);
        kit.selectTrack (t);
        column.scrollToTrack (kit.getSelectedTrack());
        return true;
    }

    if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey)
    {
        const auto dir = code == juce::KeyPress::leftKey ? -1 : 1;
        if (tab == Tab::map)
            return mapPage.stepSimilar (dir);
        const auto p = juce::jlimit (0, (int) kit.get().patterns.size() - 1, kit.get().editPattern + dir);
        sequencerPage.selectPattern (p);
        return true;
    }

    if ((code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey) && kit.get().tracks.size() > 1)
    {
        const auto t = kit.getSelectedTrack();
        kit.edit ([t] (dko::Kit& k) { k.removeTrack (t); });
        kit.selectTrack (t);
        return true;
    }

    return false;
}

void Workspace::copyPattern()
{
    const auto& k = kit.get();
    clipboard.clear();
    for (auto& t : k.tracks)
        clipboard.push_back ({ t.id, t.steps[(size_t) k.editPattern] });
}

void Workspace::pastePattern()
{
    if (clipboard.empty())
        return;
    kit.edit ([clip = clipboard] (dko::Kit& k)
    {
        for (int i = 0; i < (int) k.tracks.size(); ++i)
        {
            auto& t = k.tracks[(size_t) i];
            // Même piste (identifiant) si elle existe, sinon même position.
            const std::vector<float>* src = nullptr;
            for (auto& [id, steps] : clip)
                if (id == t.id)
                    src = &steps;
            if (src == nullptr && i < (int) clip.size())
                src = &clip[(size_t) i].second;
            if (src != nullptr)
                t.steps[(size_t) k.editPattern] = *src;
        }
    });
}

//==============================================================================
void Workspace::renameKit()
{
    auto* w = new juce::AlertWindow ("Nom du kit", {}, juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", kit.get().name);
    w->addButton ("Renommer", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Annuler", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<Workspace> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int result)
    {
        const auto name = w->getTextEditorContents ("name").trim();
        if (safe != nullptr && result == 1 && name.isNotEmpty())
            safe->kit.edit ([name] (dko::Kit& k) { k.name = name; });
    }), true);
}

void Workspace::saveKit()
{
    const auto start = kit.kitFile != juce::File() ? kit.kitFile
                     : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (juce::File::createLegalFileName (kit.get().name) + ".twinless");
    chooser = std::make_unique<juce::FileChooser> ("Enregistrer le kit", start, "*.twinless");
    juce::Component::SafePointer<Workspace> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting, [safe] (const juce::FileChooser& fc)
    {
        if (safe == nullptr || fc.getResult() == juce::File())
            return;
        auto file = fc.getResult().withFileExtension ("twinless");
        auto k = safe->kit.get();
        for (int s = 0; s < 2; ++s)
            k.fx[(size_t) s].state = safe->processor.effectState (s);
        if (k.name == "Nouveau kit")
            k.name = file.getFileNameWithoutExtension();
        if (file.replaceWithText (k.toXml()))
        {
            safe->kit.kitFile = file;
            if (k.name != safe->kit.get().name)
                safe->kit.edit ([n = k.name] (dko::Kit& kk) { kk.name = n; });
        }
        else
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Enregistrer le kit",
                                                    juce::String::fromUTF8 ("Impossible d'écrire ") + file.getFullPathName());
        }
    });
}

void Workspace::loadKit()
{
    chooser = std::make_unique<juce::FileChooser> ("Charger un kit", kit.kitFile.getParentDirectory(), "*.twinless");
    juce::Component::SafePointer<Workspace> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& fc)
    {
        if (safe == nullptr || ! fc.getResult().existsAsFile())
            return;
        dko::Kit k;
        if (! dko::Kit::fromXml (fc.getResult().loadFileAsString(), k))
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Charger un kit",
                                                    juce::String::fromUTF8 ("Ce fichier n'est pas un kit Twinless lisible."));
            return;
        }
        safe->kit.kitFile = fc.getResult();
        safe->kit.replace (k, true);
        safe->processor.syncEffectsFromKit();
    });
}

//==============================================================================
MainView::MainView (PluginProcessor& p) : AudioProcessorEditor (p), processor (p)
{
    setLookAndFeel (&lookAndFeel);
    workspace = std::make_unique<Workspace> (p);
    addAndMakeVisible (*workspace);

    // Proportions fixes : tout s'agrandit ou rétrécit d'un bloc.
    setResizable (true, true);
    setResizeLimits (designWidth * 3 / 4, designHeight * 3 / 4, designWidth * 2, designHeight * 2);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) designWidth / (double) designHeight);

    // 3.3.1 : zoom par défaut choisi par l'utilisateur, sinon la taille enregistrée dans le projet.
    const auto defaultZoom = p.getAppState().getSettings().defaultZoom;
    const auto width = defaultZoom > 0.0f ? juce::jlimit (designWidth * 3 / 4, designWidth * 2, juce::roundToInt (designWidth * defaultZoom))
                     : p.editorWidth > 0 ? juce::jlimit (designWidth * 3 / 4, designWidth * 2, p.editorWidth) : 1280;
    workspace->onZoom = [this] (float z)
    {
        const auto w = juce::jlimit (designWidth * 3 / 4, designWidth * 2, juce::roundToInt (designWidth * z));
        setSize (w, juce::roundToInt (w * (double) designHeight / designWidth));
    };
    setSize (width, juce::roundToInt (width * (double) designHeight / designWidth));
}

MainView::~MainView()
{
    workspace = nullptr;
    setLookAndFeel (nullptr);
}

void MainView::paint (juce::Graphics& g)
{
    g.fillAll (theme::background);
}

void MainView::resized()
{
    const auto scale = juce::jmin ((float) getWidth() / (float) designWidth, (float) getHeight() / (float) designHeight);
    workspace->setBounds (0, 0, designWidth, designHeight);
    workspace->setTransform (juce::AffineTransform::scale (scale));
    workspace->showZoom (scale);
    processor.editorWidth = getWidth();
}
