#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Identité « matériel de studio » : anthracite, une seule couleur signature lime acide,
// statuts affichés comme des LED. Valeurs tirées du guide de style (document de structure).
namespace theme
{
    inline const juce::Colour background { 0xff111214 };
    inline const juce::Colour panel      { 0xff1a1b1f };
    inline const juce::Colour raised     { 0xff232429 };
    inline const juce::Colour border     { 0xff2e3036 };
    inline const juce::Colour text       { 0xffecedef };
    inline const juce::Colour textDim    { 0xff8b8e96 };
    inline const juce::Colour lime       { 0xffc6f432 };
    inline const juce::Colour onLime     { 0xff111214 };
    inline const juce::Colour red        { 0xffff5a4f };
    inline const juce::Colour amber      { 0xffffb020 };
    inline const juce::Colour violet     { 0xff8f7cff };

    // Couleurs des catégories (carte des sons), choisies pour ne pas se confondre
    // avec les LED de statut (rouge, ambre, violet) ni avec le lime de sélection.
    juce::Colour categoryColour (int category);

    constexpr float radius = 6.0f;
    constexpr float smallRadius = 4.0f;

    juce::Font title (float size = 22.0f);     // titres (Space Grotesk plus tard, quand la charte sera finie)
    juce::Font body (float size = 13.0f);
    juce::Font bold (float size = 13.0f);
    juce::Font mono (float size = 12.0f);      // chiffres : durées, %, tailles, dB
    juce::Font label (float size = 10.5f);     // libellés de LED, en majuscules

    // Petite LED carrée de 8 px, avec un léger halo quand elle est allumée.
    void drawLed (juce::Graphics&, juce::Point<float> centre, juce::Colour, bool on = true, float size = 8.0f);

    // LED + libellé en majuscules ; renvoie la largeur utilisée.
    float drawLedLabel (juce::Graphics&, float x, float centreY, juce::Colour, const juce::String& text, bool on = true);

    // Le logo provisoire : monogramme « DO » dans un pad lime.
    void drawLogo (juce::Graphics&, juce::Rectangle<float>);

    juce::String formatBytes (juce::int64);
    juce::String formatSeconds (double);
    juce::String formatDate (juce::int64 millis);

    // Bouton « principal » (fond lime) : button.getProperties().set ("primary", true).
    void makePrimary (juce::Button&);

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
        void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int w, int h, bool vertical,
                            int thumbStart, int thumbSize, bool over, bool down) override;
        int getDefaultScrollbarWidth() override                              { return 8; }
        void fillTextEditorBackground (juce::Graphics&, int w, int h, juce::TextEditor&) override;
        void drawTextEditorOutline (juce::Graphics&, int w, int h, juce::TextEditor&) override;
        juce::Font getLabelFont (juce::Label&) override                      { return body(); }
    };
}
