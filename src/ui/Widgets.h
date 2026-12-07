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
                        : on ? (activeColour.isTransparent() ? theme::text : activeColour)
                             : (tint.isTransparent() ? theme::textDim.brighter (0.2f) : tint);
            const auto side = juce::jmin (r.getWidth(), r.getHeight()) * iconScale;

            if (label.isNotEmpty())
            {
                // Icône + texte (« Historique »).
                auto inner = r.reduced (12.0f, 0.0f);
                theme::drawIcon (g, icon, inner.removeFromLeft (side).withSizeKeepingCentre (side, side), colour, 1.7f);
                inner.removeFromLeft (8.0f);
                g.setColour (on ? theme::text : theme::text);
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

    // Interrupteur à glissière à deux positions (Disque / Globe) : une pastille « liquide » glisse
    // d'un côté à l'autre, s'étire pendant le mouvement puis reprend sa forme. Clic = changer.
    struct SlideSwitch final : public juce::Component, private juce::Timer
    {
        SlideSwitch (juce::String leftText, juce::String rightText) : left (std::move (leftText)), right (std::move (rightText))
        {
            setRepaintsOnMouseActivity (true);
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }

        std::function<void (bool rightOn)> onChange;
        bool isRightOn() const   { return on; }

        void setRightOn (bool shouldBeOn, bool notify)
        {
            if (on == shouldBeOn)
                return;
            on = shouldBeOn;
            startTimerHz (60);
            if (notify && onChange)
                onChange (on);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            // Clic sur un côté : ce côté ; clic sur la pastille : l'autre côté.
            const auto wantRight = e.x > getWidth() / 2;
            setRightOn (wantRight == on ? ! on : wantRight, true);
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            const auto radius = r.getHeight() * 0.5f;
            g.setColour (theme::raised.withAlpha (isMouseOver() ? 0.95f : 0.8f));
            g.fillRoundedRectangle (r, radius);

            // Pastille : position animée (pos 0..1), étirée selon la vitesse (effet liquide).
            const auto inner = r.reduced (2.0f);
            const auto half = inner.getWidth() * 0.5f;
            const auto stretch = juce::jmin (0.45f, std::abs (velocity) * 6.0f);
            const auto w = half * (1.0f + stretch);
            const auto centreX = inner.getX() + half * 0.5f + pos * half;
            auto pill = juce::Rectangle<float> (w, inner.getHeight() * (1.0f - 0.18f * stretch)).withCentre ({ centreX, inner.getCentreY() });
            pill = pill.constrainedWithin (inner);
            g.setGradientFill (juce::ColourGradient (theme::accent.brighter (0.25f), pill.getX(), pill.getY(),
                                                     theme::accent.darker (0.15f), pill.getX(), pill.getBottom(), false));
            g.fillRoundedRectangle (pill, pill.getHeight() * 0.5f);
            g.setColour (juce::Colours::white.withAlpha (0.25f));   // reflet
            g.fillRoundedRectangle (pill.reduced (pill.getHeight() * 0.3f, 0.0f).withHeight (pill.getHeight() * 0.38f).translated (0.0f, 1.5f),
                                    pill.getHeight() * 0.2f);

            g.setFont (theme::bold (11.0f));
            const auto leftArea = inner.withWidth (half), rightArea = inner.withTrimmedLeft (half);
            g.setColour (pos < 0.5f ? theme::background : theme::textDim);
            g.drawText (left, leftArea, juce::Justification::centred);
            g.setColour (pos >= 0.5f ? theme::background : theme::textDim);
            g.drawText (right, rightArea, juce::Justification::centred);
        }

    private:
        void timerCallback() override
        {
            // Ressort amorti : la pastille dépasse à peine et se pose.
            const auto target = on ? 1.0f : 0.0f;
            velocity += (target - pos) * 0.22f;
            velocity *= 0.62f;
            pos += velocity;
            if (std::abs (target - pos) < 0.002f && std::abs (velocity) < 0.002f)
            {
                pos = target;
                velocity = 0.0f;
                stopTimer();
            }
            repaint();
        }

        juce::String left, right;
        bool on = false;
        float pos = 0.0f, velocity = 0.0f;
    };

    // Couleur d'un bouton rond ou d'une glissière du séquenceur (lue par theme::LookAndFeel).
    inline void setColour (juce::Slider& s, juce::Colour c)   { s.getProperties().set ("colour", (juce::int64) c.getARGB()); s.repaint(); }
    inline void setBipolar (juce::Slider& s)                  { s.getProperties().set ("bipolar", true); }

    // « Kick_Punchy_01.wav » → « Kick_Punchy_01 »
    inline juce::String sampleName (const juce::String& path)  { return path.isEmpty() ? juce::String() : juce::File (path).getFileNameWithoutExtension(); }
}
