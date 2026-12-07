#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Identité visuelle de la 3.0 (palette « Ambre », validée le 07/12/2026) : fond gris foncé chaud
// (jamais noir), contenu posé sur le fond et séparé par de fines lignes, accent ambre doré,
// bleu acier pour la sélection, couleurs bien distinctes par famille de sons.
// Police : Inter (texte) et JetBrains Mono (chiffres), embarquées dans le plugin.
namespace theme
{
    inline const juce::Colour background { 0xff2d2c2a };
    inline const juce::Colour panel      { 0xff333230 };   // zones image (carte), menus
    inline const juce::Colour raised     { 0xff42403c };   // boutons, ligne sélectionnée, champ de recherche
    inline const juce::Colour border     { 0xff45433f };   // fines lignes de séparation
    inline const juce::Colour text       { 0xffede6d6 };
    inline const juce::Colour textDim    { 0xffa39c8a };
    inline const juce::Colour textFaint  { 0xff77726a };
    inline const juce::Colour accent     { 0xffd9a93a };   // ambre doré
    inline const juce::Colour onAccent   { 0xff1f1d1a };   // texte sur l'ambre
    inline const juce::Colour lime       { 0xfff0c96a };   // ambre clair (fin du dégradé, survol)
    inline const juce::Colour accentDark { 0xffa87f22 };
    inline const juce::Colour selection  { 0xff5b8db8 };   // bleu acier
    inline const juce::Colour green      { 0xff5fb89a };
    inline const juce::Colour red        { 0xffe0503a };
    inline const juce::Colour amber      { 0xfff0c96a };
    inline const juce::Colour violet     { 0xff9b6fd6 };

    // Couleurs des catégories (carte des sons, tri).
    juce::Colour categoryColour (int category);

    constexpr float radius = 11.0f;        // boutons, lignes sélectionnées
    constexpr float smallRadius = 8.0f;
    constexpr float mediaRadius = 18.0f;   // bannière, pochettes, carte

    juce::Typeface::Ptr defaultTypeface (bool bold);   // Inter (ou nul si le chargement a échoué)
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

    // Dégradé des boutons principaux (ambre foncé → ambre → ambre clair).
    juce::ColourGradient mainGradient (juce::Rectangle<float>);

    // Le logo : carré en dégradé avec quatre petits pads.
    void drawLogo (juce::Graphics&, juce::Rectangle<float>);

    // Icônes au trait (0 accueil, 1 dossiers, 2 doublons, 3 tri, 4 carte, 5 journal, 6 réglages,
    // 7 actualiser, 8 lecture, 9 stop, 10 cœur, 11 cœur plein, 12 historique, 13 bibliothèque,
    // 14 plus, 15 flèche droite, 16 glisser vers Ableton, 17 loupe, 18 tout voir, 19 moins,
    // 20 / 21 triangles gauche / droite, 22 fermer, 23 échange à chaud,
    // 24 flèche vers la gauche).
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
        juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
    };
}
