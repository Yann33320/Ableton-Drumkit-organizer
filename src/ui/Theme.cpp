#include "Theme.h"
#include <BinaryData.h>
#include "../core/Classifier.h"

namespace theme
{
juce::Colour categoryColour (int category)
{
    // Kick, Snare, Clap, Hi-hat fermé, Hi-hat ouvert, Cymbale, Tom, Perc, 808, FX, Voix, Non classé
    // (palette « Ambre » : 12 couleurs bien distinctes, validées par Yann le 07/12/2026).
    // 3.3.1 : puis 8 couleurs pour les catégories créées par l'utilisateur ; chaque couleur peut
    // être changée dans la page Tri.
    static const juce::uint32 colours[] = { 0xffe0503a, 0xffd9a93a, 0xff8c9be8, 0xffa3c25c, 0xff3fb8b0, 0xffe6e1d3,
                                            0xffc2307a, 0xff9b6fd6, 0xff3a5fc8, 0xff8a5a36, 0xfff29bc4, 0xff7e7a72,
                                            0xffe8873a, 0xff5fd08a, 0xff4fa3e0, 0xffd45fd0, 0xffb8b03a, 0xff6a8f6a,
                                            0xffe06a8a, 0xff8ad0d0 };
    const auto c = juce::jlimit (0, dko::Category::count - 1, category);
    if (const auto custom = dko::Category::colourOverride (c); custom != 0)
        return juce::Colour (custom);
    return juce::Colour (colours[c]);
}

//==============================================================================
// Polices embarquées : chargées une seule fois.
namespace
{
    juce::Typeface::Ptr load (const void* data, int size)
    {
        return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
    }

    struct Faces
    {
        juce::Typeface::Ptr regular  = load (BinaryData::InterRegular_ttf, BinaryData::InterRegular_ttfSize);
        juce::Typeface::Ptr semibold = load (BinaryData::InterSemiBold_ttf, BinaryData::InterSemiBold_ttfSize);
        juce::Typeface::Ptr boldFace = load (BinaryData::InterBold_ttf, BinaryData::InterBold_ttfSize);
        juce::Typeface::Ptr monoFace = load (BinaryData::JetBrainsMonoRegular_ttf, BinaryData::JetBrainsMonoRegular_ttfSize);
    };

    const Faces& faces()
    {
        static Faces f;
        return f;
    }

    juce::Font make (const juce::Typeface::Ptr& face, float size, juce::Font::FontStyleFlags fallbackStyle = juce::Font::plain)
    {
        if (face != nullptr)
            return juce::Font (juce::FontOptions (face).withHeight (size));
        return juce::FontOptions (size, fallbackStyle);
    }
}

juce::Typeface::Ptr defaultTypeface (bool boldWeight)  { return boldWeight ? faces().semibold : faces().regular; }

juce::Font title (float size)  { return make (faces().boldFace, size, juce::Font::bold).withExtraKerningFactor (-0.02f); }
juce::Font body (float size)   { return make (faces().regular, size); }
juce::Font bold (float size)   { return make (faces().semibold, size, juce::Font::bold); }
juce::Font mono (float size)   { return make (faces().monoFace, size); }
juce::Font label (float size)  { return make (faces().semibold, size, juce::Font::bold).withExtraKerningFactor (0.09f); }

void drawLed (juce::Graphics& g, juce::Point<float> c, juce::Colour colour, bool on, float size)
{
    auto r = juce::Rectangle<float> (size, size).withCentre (c);

    if (on)
    {
        g.setColour (colour.withAlpha (0.16f));
        g.fillEllipse (r.expanded (size * 0.45f));
        g.setColour (colour);
        g.fillEllipse (r);
    }
    else
    {
        g.setColour (colour.withAlpha (0.3f));
        g.fillEllipse (r);
    }
}

float drawLedLabel (juce::Graphics& g, float x, float y, juce::Colour colour, const juce::String& t, bool on)
{
    drawLed (g, { x + 4.0f, y }, colour, on, 7.0f);
    const auto f = label();
    const auto w = juce::GlyphArrangement::getStringWidth (f, t);
    g.setFont (f);
    g.setColour (on ? colour : textDim);
    g.drawText (t, juce::Rectangle<float> (x + 14.0f, y - 8.0f, w + 4.0f, 16.0f), juce::Justification::centredLeft, false);
    return 14.0f + w + 4.0f;
}

float drawPill (juce::Graphics& g, float x, float centreY, juce::Colour colour, const juce::String& t, bool withDot)
{
    const auto f = body (12.0f);
    const auto textWidth = juce::GlyphArrangement::getStringWidth (f, t);
    const auto w = textWidth + (withDot ? 32.0f : 22.0f);
    const juce::Rectangle<float> r (x, centreY - 12.0f, w, 24.0f);

    g.setColour (colour.withAlpha (0.13f));
    g.fillRoundedRectangle (r, 12.0f);

    auto tx = r.getX() + 11.0f;
    if (withDot)
    {
        g.setColour (colour);
        g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ tx + 3.5f, centreY }));
        tx += 14.0f;
    }

    g.setFont (f);
    g.setColour (colour.brighter (0.15f));
    g.drawText (t, juce::Rectangle<float> (tx, r.getY(), textWidth + 4.0f, r.getHeight()), juce::Justification::centredLeft, false);
    return w;
}

void drawLine (juce::Graphics& g, juce::Rectangle<float> r, bool vertical)
{
    g.setColour (border);
    if (vertical) g.fillRect (r.getX(), r.getY(), 1.0f, r.getHeight());
    else          g.fillRect (r.getX(), r.getY(), r.getWidth(), 1.0f);
}

juce::ColourGradient mainGradient (juce::Rectangle<float> r)
{
    juce::ColourGradient grad (accentDark, r.getX(), r.getCentreY(), lime, r.getRight(), r.getCentreY(), false);
    grad.addColour (0.55, accent);
    return grad;
}

void drawLogo (juce::Graphics& g, juce::Rectangle<float> r)
{
    // Twinless (3.2.1) : deux sons jumeaux, il n'en reste qu'un. Un disque ambre plein
    // et, décalé derrière lui, le contour en pointillés de son double effacé.
    const auto s = juce::jmin (r.getWidth(), r.getHeight());
    const auto d = s * 0.62f;
    const auto ghost = juce::Rectangle<float> (d, d).withCentre ({ r.getCentreX() + s * 0.13f, r.getCentreY() - s * 0.1f });
    const auto solid = juce::Rectangle<float> (d, d).withCentre ({ r.getCentreX() - s * 0.13f, r.getCentreY() + s * 0.1f });

    juce::Path ring;
    ring.addEllipse (ghost.reduced (s * 0.02f));
    juce::Path dashed;
    const float dashes[] = { s * 0.07f, s * 0.055f };
    juce::PathStrokeType (juce::jmax (1.0f, s * 0.045f)).createDashedStroke (dashed, ring, dashes, 2);
    g.setColour (theme::text.withAlpha (0.55f));
    g.fillPath (dashed);

    g.setGradientFill (juce::ColourGradient (lime, solid.getX(), solid.getY(), accentDark, solid.getRight(), solid.getBottom(), false));
    g.fillEllipse (solid);
    g.setColour (juce::Colours::white.withAlpha (0.22f));       // reflet
    g.fillEllipse (solid.reduced (d * 0.26f).translated (-d * 0.1f, -d * 0.12f).withHeight (d * 0.22f));
}

void drawIcon (juce::Graphics& g, int icon, juce::Rectangle<float> box, juce::Colour c, float thickness)
{
    // Dessinées sur une grille de 24 × 24, puis mises à l'échelle.
    juce::Path p;
    switch (icon)
    {
        case 0: // Accueil : maison
            p.startNewSubPath (3, 11); p.lineTo (12, 4); p.lineTo (21, 11); p.lineTo (21, 20); p.lineTo (15, 20);
            p.lineTo (15, 14); p.lineTo (9, 14); p.lineTo (9, 20); p.lineTo (3, 20); p.closeSubPath();
            break;
        case 1: // Dossiers
            p.startNewSubPath (3, 6); p.lineTo (9, 6); p.lineTo (11, 8); p.lineTo (21, 8);
            p.lineTo (21, 19); p.lineTo (3, 19); p.closeSubPath();
            break;
        case 2: // Doublons : deux carrés décalés
            p.addRoundedRectangle (3.0f, 7.0f, 13.0f, 13.0f, 3.0f);
            p.startNewSubPath (8, 4); p.lineTo (18, 4); p.quadraticTo (21, 4, 21, 7); p.lineTo (21, 17);
            break;
        case 3: // Tri : grille de pads
            for (int i = 0; i < 4; ++i)
                p.addRoundedRectangle (3.0f + (float) (i % 2) * 11.0f, 3.0f + (float) (i / 2) * 11.0f, 7.0f, 7.0f, 2.0f);
            break;
        case 4: // Carte : nuage de points
            p.addEllipse (4, 5, 4, 4); p.addEllipse (14.5f, 3.5f, 5, 5); p.addEllipse (10, 11, 4, 4);
            p.addEllipse (4.4f, 16.4f, 3.2f, 3.2f); p.addEllipse (16, 15, 4, 4);
            break;
        case 5: // Journal : lignes
            p.startNewSubPath (4, 6); p.lineTo (20, 6);
            p.startNewSubPath (4, 12); p.lineTo (20, 12);
            p.startNewSubPath (4, 18); p.lineTo (14, 18);
            break;
        case 6: // Réglages : roue crantée
        {
            constexpr int teeth = 8;
            for (int k = 0; k < teeth; ++k)
            {
                const auto a = juce::MathConstants<float>::twoPi * (float) k / (float) teeth;
                const auto step = juce::MathConstants<float>::twoPi / (float) teeth;
                const float angles[] = { a - step * 0.5f, a - step * 0.22f, a - step * 0.14f, a + step * 0.14f, a + step * 0.22f };
                const float radii[]  = { 7.0f, 7.0f, 9.6f, 9.6f, 7.0f };
                for (int j = 0; j < 5; ++j)
                {
                    const auto x = 12.0f + radii[j] * std::cos (angles[j]), y = 12.0f + radii[j] * std::sin (angles[j]);
                    if (k == 0 && j == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
                }
            }
            p.closeSubPath();
            p.addEllipse (9.0f, 9.0f, 6.0f, 6.0f);
            break;
        }
        case 8: // Lecture : triangle (plein)
        {
            juce::Path t; t.addTriangle (8, 5, 8, 19, 19, 12);
            t.applyTransform (juce::AffineTransform::scale (juce::jmin (box.getWidth(), box.getHeight()) / 24.0f).translated (box.getX(), box.getY()));
            g.setColour (c); g.fillPath (t);
            return;
        }
        case 9: // Stop : carré (plein)
            g.setColour (c);
            g.fillRoundedRectangle (box.withSizeKeepingCentre (box.getWidth() * 0.46f, box.getHeight() * 0.46f), 2.0f);
            return;
        case 10: // Cœur
            p.startNewSubPath (12, 20);
            p.cubicTo (4, 14, 2, 10, 4, 6.5f); p.cubicTo (6, 3.5f, 10, 3.5f, 12, 7);
            p.cubicTo (14, 3.5f, 18, 3.5f, 20, 6.5f); p.cubicTo (22, 10, 20, 14, 12, 20);
            p.closeSubPath();
            break;
        case 11: // Cœur plein
        {
            juce::Path h;
            h.startNewSubPath (12, 20);
            h.cubicTo (4, 14, 2, 10, 4, 6.5f); h.cubicTo (6, 3.5f, 10, 3.5f, 12, 7);
            h.cubicTo (14, 3.5f, 18, 3.5f, 20, 6.5f); h.cubicTo (22, 10, 20, 14, 12, 20);
            h.closeSubPath();
            h.applyTransform (juce::AffineTransform::scale (juce::jmin (box.getWidth(), box.getHeight()) / 24.0f).translated (box.getX(), box.getY()));
            g.setColour (c); g.fillPath (h);
            return;
        }
        case 12: // Historique : horloge
            p.addEllipse (3.5f, 3.5f, 17, 17);
            p.startNewSubPath (12, 7.5f); p.lineTo (12, 12); p.lineTo (15.5f, 14);
            break;
        case 13: // Bibliothèque : livres
            p.startNewSubPath (4, 4); p.lineTo (4, 20);
            p.startNewSubPath (8.5f, 4); p.lineTo (8.5f, 20);
            p.startNewSubPath (13, 5); p.lineTo (19.5f, 19);
            break;
        case 14: // Plus
            p.startNewSubPath (12, 5); p.lineTo (12, 19);
            p.startNewSubPath (5, 12); p.lineTo (19, 12);
            break;
        case 15: // Flèche vers la droite
            p.startNewSubPath (5, 12); p.lineTo (19, 12);
            p.startNewSubPath (13, 6); p.lineTo (19, 12); p.lineTo (13, 18);
            break;
        case 16: // Glisser vers Ableton : flèche vers le bas dans un plateau
            p.startNewSubPath (12, 3.5f); p.lineTo (12, 14);
            p.startNewSubPath (7.5f, 9.5f); p.lineTo (12, 14); p.lineTo (16.5f, 9.5f);
            p.startNewSubPath (4, 15); p.lineTo (4, 20); p.lineTo (20, 20); p.lineTo (20, 15);
            break;
        case 17: // Loupe
            p.addEllipse (4, 4, 12, 12);
            p.startNewSubPath (14.5f, 14.5f); p.lineTo (20, 20);
            break;
        case 18: // Tout voir : flèches vers les coins
            p.startNewSubPath (14, 4); p.lineTo (20, 4); p.lineTo (20, 10);
            p.startNewSubPath (20, 4); p.lineTo (13, 11);
            p.startNewSubPath (10, 20); p.lineTo (4, 20); p.lineTo (4, 14);
            p.startNewSubPath (4, 20); p.lineTo (11, 13);
            break;
        case 19: // Moins
            p.startNewSubPath (5, 12); p.lineTo (19, 12);
            break;
        case 20: // Flèche gauche (triangle plein)
        case 21: // Flèche droite (triangle plein)
        {
            juce::Path t;
            if (icon == 20) t.addTriangle (16, 6, 16, 18, 7, 12);
            else            t.addTriangle (8, 6, 8, 18, 17, 12);
            t.applyTransform (juce::AffineTransform::scale (juce::jmin (box.getWidth(), box.getHeight()) / 24.0f).translated (box.getX(), box.getY()));
            g.setColour (c); g.fillPath (t);
            return;
        }
        case 24: // Flèche vers la gauche
            p.startNewSubPath (19, 12); p.lineTo (5, 12);
            p.startNewSubPath (11, 6); p.lineTo (5, 12); p.lineTo (11, 18);
            break;
        case 22: // Fermer : croix
            p.startNewSubPath (6, 6); p.lineTo (18, 18);
            p.startNewSubPath (18, 6); p.lineTo (6, 18);
            break;
        case 23: // Échange à chaud : petite flamme
            p.startNewSubPath (12.0f, 21.5f);
            p.cubicTo (7.4f, 21.5f, 5.2f, 18.2f, 6.0f, 14.4f);
            p.cubicTo (6.7f, 11.2f, 9.6f, 9.6f, 10.0f, 6.4f);
            p.cubicTo (10.2f, 4.9f, 11.0f, 3.5f, 12.6f, 2.6f);
            p.cubicTo (13.2f, 6.2f, 18.6f, 8.8f, 18.4f, 14.6f);
            p.cubicTo (18.2f, 18.8f, 15.6f, 21.5f, 12.0f, 21.5f);
            p.closeSubPath();
            p.startNewSubPath (12.0f, 21.5f);
            p.cubicTo (10.0f, 21.5f, 9.2f, 19.6f, 9.7f, 18.0f);
            p.cubicTo (10.2f, 16.4f, 11.8f, 15.6f, 12.2f, 13.4f);
            p.cubicTo (13.8f, 14.8f, 14.9f, 16.6f, 14.5f, 18.5f);
            p.cubicTo (14.2f, 20.3f, 13.3f, 21.5f, 12.0f, 21.5f);
            break;
        case 25: // Muter : double brin (ADN)
            for (int k = 0; k < 2; ++k)
            {
                const auto phase = k == 0 ? 0.0f : juce::MathConstants<float>::pi;
                for (int j = 0; j <= 16; ++j)
                {
                    const auto y = 3.0f + 18.0f * (float) j / 16.0f;
                    const auto x = 12.0f + 6.0f * std::sin (phase + (float) j / 16.0f * juce::MathConstants<float>::twoPi);
                    if (j == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
                }
            }
            for (auto y : { 6.4f, 12.0f, 17.6f })
            {
                const auto w = 6.0f * std::abs (std::sin ((y - 3.0f) / 18.0f * juce::MathConstants<float>::twoPi));
                if (w > 1.5f) { p.startNewSubPath (12.0f - w, y); p.lineTo (12.0f + w, y); }
            }
            break;
        case 26: // Cadenas fermé
        case 27: // Cadenas ouvert
            p.addRoundedRectangle (5.0f, 11.0f, 14.0f, 10.0f, 2.0f);
            p.startNewSubPath (8.0f, 11.0f);
            p.lineTo (8.0f, 8.0f);
            p.addCentredArc (12.0f, 8.0f, 4.0f, 4.0f, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi);
            if (icon == 26) p.lineTo (16.0f, 11.0f); else p.lineTo (16.0f, 6.5f);
            break;
        case 28: // Présélection : marque-page avec un plus
        case 29: // Présélection (son déjà dedans) : marque-page coché
            p.startNewSubPath (6.0f, 3.5f); p.lineTo (18.0f, 3.5f); p.lineTo (18.0f, 21.0f);
            p.lineTo (12.0f, 16.5f); p.lineTo (6.0f, 21.0f); p.closeSubPath();
            if (icon == 28) { p.startNewSubPath (12.0f, 7.0f); p.lineTo (12.0f, 13.0f); p.startNewSubPath (9.0f, 10.0f); p.lineTo (15.0f, 10.0f); }
            else            { p.startNewSubPath (9.0f, 10.0f); p.lineTo (11.5f, 12.5f); p.lineTo (15.5f, 7.5f); }
            break;
        default: // Actualiser : flèche circulaire
            p.addCentredArc (12, 12, 7, 7, 0.0f, 0.5f, juce::MathConstants<float>::twoPi - 0.3f, true);
            p.startNewSubPath (19.5f, 3.5f); p.lineTo (19.5f, 8.0f); p.lineTo (15.0f, 8.0f);
            break;
    }

    const auto scale = juce::jmin (box.getWidth(), box.getHeight()) / 24.0f;
    p.applyTransform (juce::AffineTransform::scale (scale).translated (box.getX(), box.getY()));
    g.setColour (c);
    g.strokePath (p, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

juce::String formatBytes (juce::int64 bytes)
{
    const auto b = (double) bytes;
    if (b >= 1.0e9) return juce::String (b / 1.0e9, 2) + " Go";
    if (b >= 1.0e6) return juce::String (b / 1.0e6, 1) + " Mo";
    if (b >= 1.0e3) return juce::String (juce::roundToInt (b / 1.0e3)) + " ko";
    return juce::String (bytes) + " o";
}

juce::String formatSeconds (double s)
{
    if (s < 10.0)
        return juce::String (s, 2) + " s";

    const auto total = (int) std::lround (s);
    return juce::String (total / 60) + ":" + juce::String (total % 60).paddedLeft ('0', 2);
}

juce::String formatDate (juce::int64 millis)
{
    if (millis <= 0)
        return juce::String::fromUTF8 ("jamais");

    return juce::Time (millis).formatted ("%d/%m/%Y %H:%M");
}

void makePrimary (juce::Button& b)  { b.getProperties().set ("primary", true); }
void makeSolid (juce::Button& b)    { b.getProperties().set ("style", "solid"); }
void makeWhite (juce::Button& b)    { b.getProperties().set ("style", "white"); }
void makeChip (juce::Button& b)     { b.getProperties().set ("style", "chip"); }

//==============================================================================
juce::Typeface::Ptr LookAndFeel::getTypefaceForFont (const juce::Font& f)
{
    // Toute police « par défaut » devient Inter : même rendu partout, sans police système.
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
        if (auto face = theme::defaultTypeface (f.isBold()))
            return face;
    return LookAndFeel_V4::getTypefaceForFont (f);
}

LookAndFeel::LookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, background);
    setColour (juce::TextButton::buttonColourId, raised);
    setColour (juce::TextButton::textColourOffId, text);
    setColour (juce::TextButton::textColourOnId, background);
    setColour (juce::Label::textColourId, text);
    setColour (juce::TextEditor::backgroundColourId, raised);
    setColour (juce::TextEditor::textColourId, text);
    setColour (juce::TextEditor::highlightColourId, accent.withAlpha (0.35f));
    setColour (juce::TextEditor::highlightedTextColourId, text);
    setColour (juce::CaretComponent::caretColourId, accent);
    setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::TextEditor::focusedOutlineColourId, accent);
    setColour (juce::ScrollBar::thumbColourId, raised);
    setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::TooltipWindow::backgroundColourId, raised);
    setColour (juce::TooltipWindow::textColourId, text);
    setColour (juce::TooltipWindow::outlineColourId, border);
    setColour (juce::PopupMenu::backgroundColourId, theme::raised.withAlpha (0.5f));
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, raised);
    setColour (juce::PopupMenu::highlightedTextColourId, theme::text);
    setColour (juce::AlertWindow::backgroundColourId, theme::raised.withAlpha (0.5f));
    setColour (juce::AlertWindow::textColourId, text);
    setColour (juce::AlertWindow::outlineColourId, border);
    setColour (juce::ComboBox::backgroundColourId, raised);
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ComboBox::arrowColourId, textDim);
    setColour (juce::ComboBox::focusedOutlineColourId, accent);
    setColour (juce::Slider::thumbColourId, accent);
    setColour (juce::Slider::trackColourId, accent);
    setColour (juce::Slider::backgroundColourId, raised);
    setColour (juce::Slider::textBoxTextColourId, text);
    setColour (juce::Slider::textBoxOutlineColourId, border);
    setColour (juce::Slider::textBoxBackgroundColourId, raised);
}

void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const auto style = b.getProperties()["style"].toString();
    const auto enabled = b.isEnabled();
    const auto alpha = enabled ? 1.0f : 0.35f;

    if ((bool) b.getProperties()["primary"])
    {
        g.setGradientFill (mainGradient (r));
        g.setOpacity (alpha);
        g.fillRoundedRectangle (r, radius);
        if (enabled && (over || down))
        {
            g.setColour (down ? juce::Colours::black.withAlpha (0.12f) : theme::text.withAlpha (0.1f));
            g.fillRoundedRectangle (r, radius);
        }
        return;
    }

    if (style == "solid")
    {
        auto c = accent.withMultipliedAlpha (alpha);
        if (enabled && down) c = c.darker (0.15f);
        else if (enabled && over) c = c.brighter (0.12f);
        g.setColour (accent.withAlpha (0.25f * alpha));
        g.fillRoundedRectangle (r.translated (0.0f, 3.0f).expanded (1.0f), radius + 1.0f);
        g.setColour (c);
        g.fillRoundedRectangle (r, radius);
        return;
    }

    if (style == "white")
    {
        g.setColour ((over && enabled ? theme::text : theme::text).withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (r, 9.0f);
        return;
    }

    if (style == "chip")
    {
        const auto on = b.getToggleState();
        g.setColour (on ? theme::text : (over ? raised.brighter (0.08f) : raised));
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        return;
    }

    auto fill = b.getToggleState() ? raised.brighter (0.1f) : raised;
    if (down) fill = fill.darker (0.2f);
    else if (over && enabled) fill = fill.brighter (0.07f);

    g.setColour (fill.withMultipliedAlpha (alpha));
    g.fillRoundedRectangle (r, radius);
    g.setColour (b.getToggleState() ? accent : theme::text.withAlpha (over && enabled ? 0.12f : 0.07f));
    g.drawRoundedRectangle (r, radius, 1.0f);
}

void LookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const auto style = b.getProperties()["style"].toString();
    const auto primary = (bool) b.getProperties()["primary"];
    auto colour = text;

    if (primary)                                     colour = onAccent;
    else if (style == "solid")                       colour = onAccent;
    else if (style == "white")                       colour = background;
    else if (style == "chip" && b.getToggleState())  colour = background;
    else if (b.getToggleState())                     colour = theme::text;

    if (! b.isEnabled())
        colour = colour.withMultipliedAlpha (0.5f);

    g.setColour (colour);
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (8, 0), juce::Justification::centred, 1, 1.0f);
}

void LookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    auto r = b.getLocalBounds().toFloat();
    auto box = r.removeFromLeft (r.getHeight()).withSizeKeepingCentre (16.0f, 16.0f);

    g.setColour (b.getToggleState() ? accent : raised);
    g.fillRoundedRectangle (box, 4.0f);
    g.setColour (b.getToggleState() ? accent : (over ? textDim : theme::text.withAlpha (0.14f)));
    g.drawRoundedRectangle (box, 4.0f, 1.0f);

    if (b.getToggleState())
    {
        juce::Path tick;
        tick.startNewSubPath (box.getX() + 4.0f, box.getCentreY());
        tick.lineTo (box.getX() + 7.0f, box.getBottom() - 4.5f);
        tick.lineTo (box.getRight() - 3.5f, box.getY() + 4.5f);
        g.setColour (onAccent);
        g.strokePath (tick, juce::PathStrokeType (2.0f));
    }

    g.setColour (b.isEnabled() ? text : textDim);
    g.setFont (body());
    g.drawText (b.getButtonText(), r.withTrimmedLeft (6.0f), juce::Justification::centredLeft, true);
}

void LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    // Bouton rond du séquenceur : anneau fin, arc coloré (depuis le milieu si « bipolar »), point blanc.
    const auto colour = s.getProperties().contains ("colour") ? juce::Colour ((juce::uint32) (juce::int64) s.getProperties()["colour"]) : accent;
    const auto bipolar = (bool) s.getProperties()["bipolar"];
    const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
    const auto radiusK = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;
    const auto c = r.getCentre();
    const auto angle = start + pos * (end - start);
    const auto from = bipolar ? (start + end) * 0.5f : start;

    juce::Path ring;
    ring.addCentredArc (c.x, c.y, radiusK, radiusK, 0.0f, start, end, true);
    g.setColour (theme::text.withAlpha (0.12f));
    g.strokePath (ring, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    if (std::abs (angle - from) > 0.01f)
    {
        juce::Path arc;
        arc.addCentredArc (c.x, c.y, radiusK, radiusK, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
        g.setColour (s.isEnabled() ? colour : textDim);
        g.strokePath (arc, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    const auto dot = c.getPointOnCircumference (radiusK, angle);
    g.setColour (theme::text);
    g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (dot));
}

void LookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                                    juce::Slider::SliderStyle style, juce::Slider& s)
{
    if (style == juce::Slider::LinearVertical)
    {
        // Glissière verticale fine (densité des points de la carte).
        const auto cx = (float) x + (float) w * 0.5f;
        const juce::Rectangle<float> line (cx - 1.5f, (float) y, 3.0f, (float) h);
        g.setColour (theme::text.withAlpha (0.14f));
        g.fillRoundedRectangle (line, 1.5f);
        g.setColour (s.isEnabled() ? accent : textDim);
        g.fillRoundedRectangle (line.withTop (pos), 1.5f);
        g.setColour (theme::text);
        g.fillEllipse (juce::Rectangle<float> (12.0f, 12.0f).withCentre ({ cx, pos }));
        juce::ignoreUnused (minPos, maxPos);
        return;
    }

    if (s.getProperties().contains ("colour"))
    {
        // Petite glissière du séquenceur (filtre, envois, swing) : trait fin, depuis le milieu si « bipolar ».
        const auto colour = juce::Colour ((juce::uint32) (juce::int64) s.getProperties()["colour"]);
        const auto bipolar = (bool) s.getProperties()["bipolar"];
        const auto cy = (float) y + (float) h * 0.5f;
        const juce::Rectangle<float> line ((float) x, cy - 1.0f, (float) w, 2.0f);
        g.setColour (theme::text.withAlpha (0.12f));
        g.fillRoundedRectangle (line, 1.0f);
        const auto origin = bipolar ? line.getCentreX() : line.getX();
        g.setColour (s.isEnabled() ? colour : textDim);
        g.fillRoundedRectangle (juce::Rectangle<float> (juce::jmin (origin, pos), cy - 1.0f, std::abs (pos - origin), 2.0f), 1.0f);
        if (bipolar)
        {
            g.setColour (theme::text.withAlpha (0.35f));
            g.fillRect (line.getCentreX() - 0.5f, cy - 4.0f, 1.0f, 8.0f);
        }
        g.setColour (theme::text);
        g.fillEllipse (juce::Rectangle<float> (9.0f, 9.0f).withCentre ({ pos, cy }));
        juce::ignoreUnused (minPos, maxPos, style);
        return;
    }

    const auto cy = (float) y + (float) h * 0.5f;
    const juce::Rectangle<float> track ((float) x, cy - 2.0f, (float) w, 4.0f);

    g.setColour (raised);
    g.fillRoundedRectangle (track, 2.0f);
    if (s.isEnabled()) g.setGradientFill (mainGradient (track));
    else               g.setColour (textDim);
    g.fillRoundedRectangle (track.withRight (pos), 2.0f);

    const auto thumb = juce::Rectangle<float> (16.0f, 16.0f).withCentre ({ pos, cy });
    g.setColour (accent.withAlpha (0.25f));
    g.fillEllipse (thumb.expanded (3.0f));
    g.setColour (theme::text);
    g.fillEllipse (thumb);
}

void LookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical,
                                 int thumbStart, int thumbSize, bool over, bool down)
{
    const auto thumb = vertical ? juce::Rectangle<int> (x + 2, thumbStart, w - 4, thumbSize)
                                : juce::Rectangle<int> (thumbStart, y + 2, thumbSize, h - 4);
    g.setColour (over || down ? textDim.withAlpha (0.6f) : raised.brighter (0.1f));
    g.fillRoundedRectangle (thumb.toFloat(), 3.0f);
}

void LookAndFeel::fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor&)
{
    g.setColour (raised);
    g.fillRoundedRectangle (juce::Rectangle<float> ((float) w, (float) h), radius);
}

void LookAndFeel::drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& e)
{
    if (e.hasKeyboardFocus (true))
    {
        g.setColour (accent.withAlpha (0.8f));
        g.drawRoundedRectangle (juce::Rectangle<float> ((float) w, (float) h).reduced (0.5f), radius, 1.0f);
    }
}

void LookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const juce::Rectangle<float> r (0.0f, 0.0f, (float) w, (float) h);
    g.setColour (raised);
    g.fillRoundedRectangle (r, radius);
    if (box.hasKeyboardFocus (true))
    {
        g.setColour (accent.withAlpha (0.8f));
        g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
    }

    juce::Path arrow;
    const auto ax = (float) w - 18.0f, ay = (float) h * 0.5f;
    arrow.startNewSubPath (ax - 4.0f, ay - 2.0f);
    arrow.lineTo (ax, ay + 2.0f);
    arrow.lineTo (ax + 4.0f, ay - 2.0f);
    g.setColour (textDim);
    g.strokePath (arrow, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
}
