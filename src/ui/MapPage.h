#pragma once

#include "Theme.h"
#include "../AppState.h"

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

    // Depuis une autre page : sélectionne le son et centre la carte dessus.
    void focusSound (int sound);

private:
    //==========================================================================
    class Canvas final : public juce::Component
    {
    public:
        explicit Canvas (MapPage& o) : owner (o) {}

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
        void resetView()                                         { zoom = 1.0f; centre = { 0.5f, 0.5f }; invalidate(); }
        void zoomBy (float factor, juce::Point<float> around);    // around : point de l'écran qui reste fixe
        float getZoom() const                                    { return zoom; }
        void centreOn (juce::Point<float> p, float newZoom);
        juce::Point<float> toScreen (juce::Point<float>) const;
        juce::Point<float> toMap (juce::Point<float>) const;
        float dotRadius() const;
        int soundAt (juce::Point<float> screen) const;

    private:
        void rebuildCache();
        void setHovered (int);

        MapPage& owner;
        float zoom = 1.0f;
        juce::Point<float> centre { 0.5f, 0.5f };
        juce::Image cache;
        bool cacheValid = false;
        std::vector<std::pair<int, juce::Point<float>>> pads;   // « pads » nommés : centre de chaque catégorie (coordonnées carte)

        juce::Point<float> dragStartCentre;
        int downSound = -1;
        bool dragging = false, draggedOut = false;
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
    struct Chip final : public juce::Button
    {
        Chip (MapPage&, int category);
        void paintButton (juce::Graphics&, bool over, bool down) override;

        MapPage& owner;
        int category;
    };

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;

    void refreshData();
    void updateFilters();
    void select (int sound, bool playIt);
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
    std::array<bool, dko::Category::count> shownCategories {};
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
    juce::TextButton playButton { juce::String::fromUTF8 ("Écouter") };
    juce::TextButton zoomIn { "+" }, zoomOut { juce::String::fromUTF8 ("−") }, zoomFit { "Tout voir" };
    juce::TextButton sortButton { juce::String::fromUTF8 ("Voir dans le Tri") };

    juce::Rectangle<int> filterBar, side, info, similarHeader;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MapPage)
};
