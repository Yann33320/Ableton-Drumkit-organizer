#pragma once

#include "Widgets.h"
#include "../AppState.h"
#include "../KitModel.h"

// Page Carte (v2) : chaque son est une LED, rapprochée des sons qui lui ressemblent et
// colorée par catégorie. Survol : le point s'anime avec un petit son d'interface.
// Clic : on écoute le son et ses 10 plus proches voisins s'affichent à droite.
// Un point ou un son de la liste peut être glissé directement dans Ableton.
class MapPage final : public juce::Component,
                      private juce::ChangeListener,
                      private juce::Timer
{
public:
    explicit MapPage (AppState&);
    ~MapPage() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;

    bool keyPressed (const juce::KeyPress&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void leaveSearch();                                 // la barre de recherche rend le clavier
    bool deselect();                                    // Échap : plus de son choisi (faux s'il n'y en avait pas)

    // Depuis une autre page : sélectionne le son et centre la carte dessus.
    void focusSound (int sound);

    // 2.8 : pistes du séquenceur (points nommés sur la carte, flèches de la colonne).
    void setKitModel (KitModel*);
    void assignToTrack (int track);                     // met le son choisi sur la piste
    void layerOnTrack (int track);                      // 3.3.1 : empile le son choisi sur la piste (Maj + flèche)
    std::pair<juce::String, int> currentSound() const;  // chemin et catégorie du son écouté / choisi (vide sinon)
    std::function<void (int track)> onAssigned;         // un son vient d'être mis sur la piste
    void setHotSwapTrack (int track)                    { hotSwapTrack = track; }   // -1 : éteint
    std::function<void (juce::Colour)> onSelectionColour;   // transparent = aucun son choisi
    void focusSearch()                                  { search.grabKeyboardFocus(); }

    // Flèches ◀ ▶ (et clavier) : son similaire suivant / précédent, ou pas dans l'historique.
    bool stepSimilar (int direction);

private:
    //==========================================================================
    class Canvas final : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit Canvas (MapPage& o) : owner (o)
        {
            setTooltip (juce::String::fromUTF8 ("Carte des sons : chaque point est un son, les sons proches se ressemblent. Clic : écouter ; glisser un point : vers Ableton ; clic droit + glisser : se déplacer ; molette : zoom."));
        }

        void paint (juce::Graphics&) override;
        void resized() override                                  { invalidate(); }
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

        void invalidate()                                        { cacheValid = false; repaint(); }
        void resetView()                                         { zoom = 1.0f; centre = { 0.5f, 0.5f }; yaw = pitch = 0.0f; invalidate(); }
        void zoomBy (float factor, juce::Point<float> around);    // around : point de l'écran qui reste fixe
        float getZoom() const                                    { return zoom; }
        void centreOn (juce::Point<float> p, float newZoom);
        juce::Point<float> toScreen (juce::Point<float>) const;
        juce::Point<float> toMap (juce::Point<float>) const;
        float dotRadius() const;
        int soundAt (juce::Point<float> screen) const;
        int nearestSound (juce::Point<float> screen) const;      // le plus proche à l'écran, à n'importe quelle distance
        float lodFade (int sound) const;                         // 0 = pas dessiné à ce zoom, 1 = dessiné
        static constexpr int pointBudget = 4000;                 // points dessinés au plus, carte entière
        static constexpr float baseScale = 0.74f;                // carte entière : le disque tient avec de la marge

        // Globe 3D (option) : le disque est posé sur une sphère (projection à aires égales, les
        // voisins restent voisins) qu'on fait tourner en glissant. L'arrière est pâle et non cliquable.
        void setGlobe (bool);
        bool isIntroRunning() const;                             // arrivée sur le globe (zoom et rotation doux)
        bool isGlobe() const                                     { return globe; }
        float depthOf (juce::Point<float> mapPoint) const;       // globe : > 0 devant, < 0 derrière ; disque : 1
        bool isFront (int sound) const;

    private:
        void rebuildCache();
        void setHovered (int);

        MapPage& owner;
        float zoom = 1.0f;
        juce::Point<float> centre { 0.5f, 0.5f };
        juce::Image cache;
        bool cacheValid = false;
        float lodKeep = 1.0f;
        std::vector<std::pair<int, juce::Point<float>>> pads;   // « pads » nommés : centre de chaque catégorie (coordonnées carte)

        juce::Point<float> dragStartCentre;
        int downSound = -1;
        bool dragging = false, draggedOut = false, navigating = false;   // navigating : clic droit (navigation seulement)
        double introStart = -1.0;                                // début de l'arrivée sur le globe

        struct Vec3 { float x, y, z; };
        bool globe = false;
        float yaw = 0.0f, pitch = 0.0f, dragYaw = 0.0f, dragPitch = 0.0f;
        float discRadius = 0.46f;                                // rayon du nuage (coordonnées carte)
        const void* discOf = nullptr;
        Vec3 toSphere (juce::Point<float>) const;
        Vec3 rotated (Vec3) const;
        float globeRadius() const;
        double lastTick = 0.0;
    };

    //==========================================================================
    class SimilarList final : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit SimilarList (MapPage& o) : owner (o) {}

        void paint (juce::Graphics&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;

        static constexpr int rowHeight = 34;

    private:
        int rowAt (int y) const;

        MapPage& owner;
        int hoverRow = -1, downRow = -1;
        bool draggedOut = false;
    };

    //==========================================================================
    // Barre de similarité, posée en bas de la carte : ◀, points cliquables, ▶, Historique, cœur, dossier.
    class SimilarityBar final : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit SimilarityBar (MapPage&);
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;
        void mouseDown (const juce::MouseEvent&) override;

        widgets::IconButton history { 12, false }, pin { 28 }, heart { 10 }, folder { 1 };

    private:
        juce::Rectangle<float> dotsArea() const;
        juce::Rectangle<float> leftArrow() const;
        juce::Rectangle<float> rightArrow() const;
        int dotAt (juce::Point<float>) const;
        juce::Point<float> dotCentre (int k) const;

        MapPage& owner;
        int hoverDot = -1;
    };

    //==========================================================================
    struct Chip final : public juce::Button
    {
        Chip (MapPage&, int category);
        void paintButton (juce::Graphics&, bool over, bool down) override;
        void clicked (const juce::ModifierKeys&) override;

        MapPage& owner;
        int category;
    };

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;

    void refreshData();
    void updateFilters();
    void select (int sound, bool playIt, bool remember = true);
    void updateSelectionButtons();
    int current() const                         { return previewed >= 0 ? previewed : selected; }   // son écouté (ou choisi)
    struct ListRow { int sound; float percent; };   // percent < 0 : présélection
    std::vector<ListRow> listRows() const;          // volet de droite : similaires ou présélection
    void preview (int sound);                       // écoute un son de la liste : le cercle de la carte le suit
    void playSound (int sound);
    bool isPlaying (int sound) const;
    void dragOut (int sound, juce::Component* source);
    bool isVisibleSound (int sound) const       { return juce::isPositiveAndBelow (sound, (int) visible.size()) && visible[(size_t) sound]; }
    juce::Colour colourOf (int sound) const;
    float animationTime() const;

    AppState& state;
    std::shared_ptr<const MapData> map;
    std::shared_ptr<const dko::ScanResults> results;

    std::vector<juce::uint8> visible, matches;     // par son : passe les filtres / correspond à la recherche
    std::vector<int> categories;                   // catégorie de chaque son (copie, pour dessiner vite)
    std::array<int, dko::Category::count> counts {};
    std::array<bool, dko::Category::count> pickedCategories {};   // aucune choisie = toutes affichées
    bool isCategoryShown (int c) const;
    std::vector<juce::uint8> loops;                // par son : boucle (1) ou son seul (0)
    std::shared_ptr<const dko::ScanResults> loopsOf;
    bool loopsOnly = false;                        // faux : sons seuls (par défaut) ; vrai : boucles
    bool searching = false;

    int selected = -1, hovered = -1, previewed = -1, playingSound = -1;
    double hoverStart = 0.0, selectStart = 0.0;
    std::vector<dko::SoundMap::Neighbour> neighbours;

    Canvas canvas { *this };
    SimilarList similar { *this };
    juce::OwnedArray<Chip> chips;
    juce::TextButton allChip { "Tout" };
    juce::ComboBox genreFilter;
    juce::TextEditor search;
    juce::ToggleButton onlyLibrary { juce::String::fromUTF8 ("Bibliothèque propre seulement") };
    widgets::IconButton zoomIn { 14 }, zoomOut { 19 }, zoomFit { 18 };
    widgets::SlideSwitch viewSwitch { "Disque", "Globe" };   // petit interrupteur, en haut à droite de la carte
    std::vector<juce::uint8> pinned;               // par son : toujours dessiné (kit, favori)
    int numVisible = 0;                            // sons qui passent les filtres
    juce::TextButton favouritesChip { juce::String::fromUTF8 ("♥  Favoris") };
    juce::TextButton loopsChip { juce::String::fromUTF8 ("Boucles") };
    SimilarityBar simBar { *this };

    KitModel* kit = nullptr;
    int hotSwapTrack = -1;
    std::map<juce::String, int> indexOfPath;       // chemin → indice du son (pistes sur la carte)
    std::vector<int> history;                      // sons choisis, du plus ancien au plus récent
    int historyPos = -1;
    bool favouritesOnly = false;
    juce::TextButton sortButton { juce::String::fromUTF8 ("Voir dans le Tri") };

    bool showShortlist = false;                    // volet de droite : présélection au lieu des similaires
    juce::Rectangle<int> filterBar, side, info, similarHeader, similarTab, shortlistTab;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MapPage)
};
