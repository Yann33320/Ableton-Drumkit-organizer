#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Identité visuelle validée le 06/12/2026 (version « sans blocs ») : fond presque noir,
// contenu posé directement sur le fond et séparé par de fines lignes, accent bleu électrique,
// dégradé bleu → vert → lime sur les boutons principaux, points de couleur lumineux par catégorie.
// Seules les zones « image » (bannière, pochettes, carte des sons) gardent des coins arrondis.
// Référence : maquettes/style-sombre-sans-cartes/source.html.
namespace theme
{
    inline const juce::Colour background { 0xff0b0c10 };
    inline const juce::Colour panel      { 0xff0e0f14 };   // à peine plus clair que le fond (zones image, menus)
    inline const juce::Colour raised     { 0xff1c1d23 };   // boutons, ligne sélectionnée, champ de recherche
    inline const juce::Colour border     { 0xff1d1e23 };   // fines lignes de séparation (blanc à 7 %)
    inline const juce::Colour text       { 0xfff2f3f5 };
    inline const juce::Colour textDim    { 0xff8b8d97 };
    inline const juce::Colour textFaint  { 0xff5d606b };
    inline const juce::Colour accent     { 0xff3d6bff };   // bleu électrique
    inline const juce::Colour onAccent   { 0xffffffff };
    inline const juce::Colour lime       { 0xffb8f23a };   // fin du dégradé des boutons principaux
    inline const juce::Colour green      { 0xff2ee6a8 };
    inline const juce::Colour red        { 0xffff4d6d };
    inline const juce::Colour amber      { 0xffffb02e };
    inline const juce::Colour violet     { 0xffb36bff };

    // Couleurs des catégories (carte des sons, tri).
    juce::Colour categoryColour (int category);

    constexpr float radius = 11.0f;        // boutons, lignes sélectionnées
    constexpr float smallRadius = 8.0f;
    constexpr float mediaRadius = 18.0f;   // bannière, pochettes, carte

    juce::Font title (float size = 26.0f);
    juce::Font body (float size = 13.0f);
    juce::Font bold (float size = 13.0f);
    juce::Font mono (float size = 12.0f);      // chiffres : durées, %, tailles, chemins
    juce::Font label (float size = 10.5f);     // petits titres en majuscules espacées

    // Point de couleur rond, avec un léger halo quand il est allumé.
    void drawLed (juce::Graphics&, juce::Point<float> centre, juce::Colour, bool on = true, float size = 8.0f);

    // Point + libellé ; renvoie la largeur utilisée.
    float drawLedLabel (juce::Graphics&, float x, float centreY, juce::Colour, const juce::String& text, bool on = true);

    // Pastille arrondie (fond coloré léger, point, texte) ; renvoie la largeur utilisée.
    float drawPill (juce::Graphics&, float x, float centreY, juce::Colour, const juce::String& text, bool withDot = true);

    // Fine ligne de séparation horizontale ou verticale.
    void drawLine (juce::Graphics&, juce::Rectangle<float> r, bool vertical = false);

    // Dégradé des boutons principaux (bleu → vert → lime).
    juce::ColourGradient mainGradient (juce::Rectangle<float>);

    // Le logo : carré en dégradé avec quatre petits pads.
    void drawLogo (juce::Graphics&, juce::Rectangle<float>);

    // Icônes au trait (0 accueil, 1 dossiers, 2 doublons, 3 tri, 4 carte, 5 journal, 6 réglages,
    // 7 actualiser, 8 lecture, 9 stop, 10 cœur, 11 cœur plein, 12 historique, 13 bibliothèque,
    // 14 plus, 15 flèche droite, 16 glisser vers Ableton, 17 loupe, 18 tout voir, 19 moins,
    // 20 / 21 triangles gauche / droite).
    void drawIcon (juce::Graphics&, int icon, juce::Rectangle<float> box, juce::Colour, float thickness = 1.6f);

    juce::String formatBytes (juce::int64);
    juce::String formatSeconds (double);
    juce::String formatDate (juce::int64 millis);

    // Styles de bouton : button.getProperties().set ("style", …).
    void makePrimary (juce::Button&);   // dégradé, texte sombre
    void makeSolid (juce::Button&);     // bleu plein, texte blanc
    void makeWhite (juce::Button&);     // blanc, texte sombre
    void makeChip (juce::Button&);      // pastille ; active (toggle) = blanche

    class LookAndFeel final : public juce::LookAndFeel_V4
    {
    public:
        LookAndFeel();

        void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
        void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
        juce::Font getTextButtonFont (juce::TextButton&, int) override       { return bold (12.5f); }
        void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
        void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float min, float max,
                               juce::Slider::SliderStyle, juce::Slider&) override;
        void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
        void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int w, int h, bool vertical,
                            int thumbStart, int thumbSize, bool over, bool down) override;
        int getDefaultScrollbarWidth() override                              { return 8; }
        void fillTextEditorBackground (juce::Graphics&, int w, int h, juce::TextEditor&) override;
        void drawTextEditorOutline (juce::Graphics&, int w, int h, juce::TextEditor&) override;
        void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
        juce::Font getLabelFont (juce::Label&) override                      { return body(); }
    };
}
