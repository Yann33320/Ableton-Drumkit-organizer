#pragma once

#include "Theme.h"

// Petits éléments partagés par la Carte, le Séquenceur et la barre du haut.
namespace widgets
{
    // Bouton icône : rond (fond gris) ou carré arrondi, avec état « actif » optionnel.
    struct IconButton final : public juce::Button
    {
        explicit IconButton (int iconId, bool roundShape = true) : juce::Button ({}), icon (iconId), round (roundShape) {}

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            const auto on = getToggleState();
            auto fill = on ? (activeColour.isTransparent() ? theme::accent.withAlpha (0.18f) : activeColour.withAlpha (0.18f))
                           : theme::raised;
            if (down)                       fill = fill.darker (0.2f);
            else if (over && isEnabled())   fill = fill.brighter (0.12f);

            g.setColour (fill);
            if (round) g.fillEllipse (r);
            else       g.fillRoundedRectangle (r, theme::radius);

            if (on)
            {
                g.setColour ((activeColour.isTransparent() ? theme::accent : activeColour).withAlpha (0.6f));
                if (round) g.drawEllipse (r.reduced (0.5f), 1.0f);
                else       g.drawRoundedRectangle (r.reduced (0.5f), theme::radius, 1.0f);
            }

            auto colour = ! isEnabled() ? theme::textFaint
                        : on ? (activeColour.isTransparent() ? juce::Colours::white : activeColour)
                             : (tint.isTransparent() ? juce::Colour (0xffc4c6cd) : tint);
            const auto side = juce::jmin (r.getWidth(), r.getHeight()) * iconScale;

            if (label.isNotEmpty())
            {
                // Icône + texte (« Historique »).
                auto inner = r.reduced (12.0f, 0.0f);
                theme::drawIcon (g, icon, inner.removeFromLeft (side).withSizeKeepingCentre (side, side), colour, 1.7f);
                inner.removeFromLeft (8.0f);
                g.setColour (on ? juce::Colours::white : theme::text);
                g.setFont (theme::bold (12.5f));
                g.drawText (label, inner, juce::Justification::centredLeft);
                return;
            }

            theme::drawIcon (g, icon, r.withSizeKeepingCentre (side, side), colour, 1.7f);
        }

        int icon;
        bool round;
        float iconScale = 0.46f;
        juce::Colour tint { juce::Colours::transparentBlack }, activeColour { juce::Colours::transparentBlack };
        juce::String label;
    };

    // Couleur d'un bouton rond ou d'une glissière du séquenceur (lue par theme::LookAndFeel).
    inline void setColour (juce::Slider& s, juce::Colour c)   { s.getProperties().set ("colour", (juce::int64) c.getARGB()); s.repaint(); }
    inline void setBipolar (juce::Slider& s)                  { s.getProperties().set ("bipolar", true); }

    // « Kick_Punchy_01.wav » → « Kick_Punchy_01 »
    inline juce::String sampleName (const juce::String& path)  { return path.isEmpty() ? juce::String() : juce::File (path).getFileNameWithoutExtension(); }
}
