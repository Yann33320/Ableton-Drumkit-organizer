#include "Theme.h"

namespace theme
{
juce::Colour categoryColour (int category)
{
    // Kick, Snare, Clap, Hi-hat fermé, Hi-hat ouvert, Cymbale, Tom, Perc, 808, FX, Voix, Non classé
    static const juce::uint32 colours[] = { 0xffff6b8a, 0xff4fb3ff, 0xffffd166, 0xff2ee6c5, 0xff7ef0ff, 0xffb8e3ff,
                                            0xffff9a5c, 0xffe07bff, 0xffff4fd8, 0xff9a8cff, 0xff5ce07a, 0xff6c7079 };
    return juce::Colour (colours[juce::jlimit (0, 11, category)]);
}

juce::Font title (float size)  { return juce::FontOptions (size, juce::Font::bold).withKerningFactor (-0.01f); }
juce::Font body (float size)   { return juce::FontOptions (size); }
juce::Font bold (float size)   { return juce::FontOptions (size, juce::Font::bold); }
juce::Font mono (float size)   { return juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), size, juce::Font::plain); }
juce::Font label (float size)  { return juce::FontOptions (size, juce::Font::bold).withKerningFactor (0.08f); }

void drawLed (juce::Graphics& g, juce::Point<float> c, juce::Colour colour, bool on, float size)
{
    auto r = juce::Rectangle<float> (size, size).withCentre (c);

    if (on)
    {
        g.setColour (colour.withAlpha (0.18f));
        g.fillRoundedRectangle (r.expanded (3.0f), 3.0f);
        g.setColour (colour.withAlpha (0.35f));
        g.fillRoundedRectangle (r.expanded (1.5f), 2.5f);
        g.setColour (colour);
        g.fillRoundedRectangle (r, 1.5f);
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.fillRect (r.reduced (size * 0.25f).withHeight (1.0f));
    }
    else
    {
        g.setColour (colour.withAlpha (0.22f));
        g.fillRoundedRectangle (r, 1.5f);
    }
}

float drawLedLabel (juce::Graphics& g, float x, float y, juce::Colour colour, const juce::String& t, bool on)
{
    drawLed (g, { x + 4.0f, y }, colour, on);
    const auto f = label();
    const auto w = juce::GlyphArrangement::getStringWidth (f, t);
    g.setFont (f);
    g.setColour (on ? colour : textDim);
    g.drawText (t, juce::Rectangle<float> (x + 14.0f, y - 8.0f, w + 4.0f, 16.0f), juce::Justification::centredLeft, false);
    return 14.0f + w + 4.0f;
}

void drawLogo (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (lime.withAlpha (0.15f));
    g.fillRoundedRectangle (r.expanded (2.0f), radius + 2.0f);
    g.setColour (lime);
    g.fillRoundedRectangle (r, radius);
    g.setColour (onLime);
    g.setFont (title (r.getHeight() * 0.42f));
    g.drawText ("DO", r, juce::Justification::centred, false);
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

void makePrimary (juce::Button& b)
{
    b.getProperties().set ("primary", true);
}

//==============================================================================
LookAndFeel::LookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, background);
    setColour (juce::TextButton::buttonColourId, raised);
    setColour (juce::TextButton::textColourOffId, text);
    setColour (juce::TextButton::textColourOnId, onLime);
    setColour (juce::Label::textColourId, text);
    setColour (juce::TextEditor::backgroundColourId, background);
    setColour (juce::TextEditor::textColourId, text);
    setColour (juce::TextEditor::highlightColourId, lime.withAlpha (0.3f));
    setColour (juce::TextEditor::highlightedTextColourId, text);
    setColour (juce::CaretComponent::caretColourId, lime);
    setColour (juce::TextEditor::outlineColourId, border);
    setColour (juce::TextEditor::focusedOutlineColourId, lime);
    setColour (juce::ScrollBar::thumbColourId, border);
    setColour (juce::ListBox::backgroundColourId, panel);
    setColour (juce::ListBox::outlineColourId, border);
    setColour (juce::TooltipWindow::backgroundColourId, raised);
    setColour (juce::TooltipWindow::textColourId, text);
    setColour (juce::TooltipWindow::outlineColourId, border);
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, raised);
    setColour (juce::PopupMenu::highlightedTextColourId, lime);
    setColour (juce::AlertWindow::backgroundColourId, panel);
    setColour (juce::AlertWindow::textColourId, text);
    setColour (juce::AlertWindow::outlineColourId, border);
    setColour (juce::ComboBox::backgroundColourId, panel);
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::ComboBox::outlineColourId, border);
    setColour (juce::ComboBox::arrowColourId, textDim);
    setColour (juce::ComboBox::focusedOutlineColourId, lime);
    setColour (juce::Slider::thumbColourId, lime);
    setColour (juce::Slider::trackColourId, lime);
    setColour (juce::Slider::backgroundColourId, border);
    setColour (juce::Slider::textBoxTextColourId, text);
    setColour (juce::Slider::textBoxOutlineColourId, border);
    setColour (juce::Slider::textBoxBackgroundColourId, background);
}

void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const auto primary = (bool) b.getProperties()["primary"];
    const auto enabled = b.isEnabled();

    if (primary)
    {
        auto c = enabled ? lime : lime.withAlpha (0.25f);
        if (down) c = c.darker (0.15f);
        else if (over) c = c.brighter (0.15f);
        g.setColour (c);
        g.fillRoundedRectangle (r, smallRadius);
        return;
    }

    auto fill = b.getToggleState() ? raised.brighter (0.08f) : raised;
    if (down) fill = fill.darker (0.2f);
    else if (over && enabled) fill = fill.brighter (0.06f);

    g.setColour (fill);
    g.fillRoundedRectangle (r, smallRadius);
    g.setColour (b.getToggleState() ? lime : (over && enabled ? border.brighter (0.4f) : border));
    g.drawRoundedRectangle (r, smallRadius, 1.0f);
}

void LookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const auto primary = (bool) b.getProperties()["primary"];
    auto colour = primary ? onLime : (b.getToggleState() ? lime : text);

    if (! b.isEnabled())
        colour = primary ? onLime.withAlpha (0.6f) : textDim.withAlpha (0.6f);

    g.setColour (colour);
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (8, 0), juce::Justification::centred, 1);
}

void LookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    auto r = b.getLocalBounds().toFloat();
    auto box = r.removeFromLeft (r.getHeight()).withSizeKeepingCentre (16.0f, 16.0f);

    g.setColour (b.getToggleState() ? lime : raised);
    g.fillRoundedRectangle (box, 3.0f);
    g.setColour (b.getToggleState() ? lime : (over ? textDim : border.brighter (0.2f)));
    g.drawRoundedRectangle (box, 3.0f, 1.0f);

    if (b.getToggleState())
    {
        juce::Path tick;
        tick.startNewSubPath (box.getX() + 4.0f, box.getCentreY());
        tick.lineTo (box.getX() + 7.0f, box.getBottom() - 4.5f);
        tick.lineTo (box.getRight() - 3.5f, box.getY() + 4.5f);
        g.setColour (onLime);
        g.strokePath (tick, juce::PathStrokeType (2.0f));
    }

    g.setColour (b.isEnabled() ? text : textDim);
    g.setFont (body());
    g.drawText (b.getButtonText(), r.withTrimmedLeft (6.0f), juce::Justification::centredLeft, true);
}

void LookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                    juce::Slider::SliderStyle, juce::Slider& s)
{
    const auto cy = (float) y + (float) h * 0.5f;
    const juce::Rectangle<float> track ((float) x, cy - 2.0f, (float) w, 4.0f);

    g.setColour (border);
    g.fillRoundedRectangle (track, 2.0f);
    g.setColour (s.isEnabled() ? lime : textDim);
    g.fillRoundedRectangle (track.withRight (pos), 2.0f);

    const auto thumb = juce::Rectangle<float> (10.0f, 18.0f).withCentre ({ pos, cy });
    g.setColour (text);
    g.fillRoundedRectangle (thumb, 2.0f);
    g.setColour (background);
    g.fillRect (thumb.withSizeKeepingCentre (2.0f, 8.0f));
}

void LookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical,
                                 int thumbStart, int thumbSize, bool over, bool down)
{
    const auto thumb = vertical ? juce::Rectangle<int> (x + 2, thumbStart, w - 4, thumbSize)
                                : juce::Rectangle<int> (thumbStart, y + 2, thumbSize, h - 4);
    g.setColour (over || down ? textDim : border.brighter (0.15f));
    g.fillRoundedRectangle (thumb.toFloat(), 2.0f);
}

void LookAndFeel::fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor&)
{
    g.setColour (background);
    g.fillRoundedRectangle (juce::Rectangle<float> ((float) w, (float) h), smallRadius);
}

void LookAndFeel::drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& e)
{
    g.setColour (e.hasKeyboardFocus (true) ? lime : border);
    g.drawRoundedRectangle (juce::Rectangle<float> ((float) w, (float) h).reduced (0.5f), smallRadius, 1.0f);
}
}
