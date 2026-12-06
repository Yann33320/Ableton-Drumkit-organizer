#include "JournalPage.h"

using namespace dko;

namespace
{
    constexpr int undoWidth = 96, openWidth = 86;

    void drawChip (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& text, juce::Colour colour)
    {
        g.setColour (colour.withAlpha (0.1f));
        g.fillRoundedRectangle (r, theme::smallRadius);
        g.setColour (colour.withAlpha (0.6f));
        g.drawRoundedRectangle (r.reduced (0.5f), theme::smallRadius, 1.0f);
        g.setColour (colour);
        g.setFont (theme::bold (12.0f));
        g.drawText (text, r, juce::Justification::centred);
    }
}

JournalPage::JournalPage (AppState& s) : state (s)
{
    list.setRowHeight (68);
    list.setColour (juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    addAndMakeVisible (list);

    state.addChangeListener (this);
}

JournalPage::~JournalPage()
{
    state.removeChangeListener (this);
}

void JournalPage::changeListenerCallback (juce::ChangeBroadcaster*)
{
    list.updateContent();
    list.repaint();
    repaint();
}

int JournalPage::getNumRows()
{
    return (int) state.getJournal().size();
}

void JournalPage::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool)
{
    const auto& journal = state.getJournal();
    if (! juce::isPositiveAndBelow (row, (int) journal.size()))
        return;

    const auto& e = journal[(size_t) row];
    auto r = juce::Rectangle<float> ((float) w, (float) h).reduced (0.0f, 3.0f);

    g.setColour (theme::panel);
    g.fillRoundedRectangle (r, theme::smallRadius);

    const auto colour = e.undone ? theme::textDim : e.interrupted ? theme::amber : theme::lime;
    theme::drawLed (g, { 20.0f, r.getY() + 20.0f }, colour, ! e.undone);

    auto right = r.removeFromRight ((float) (undoWidth + openWidth + 16));
    if (e.undone)
    {
        theme::drawLedLabel (g, right.getX() + 30.0f, right.getCentreY(), theme::textDim, juce::String::fromUTF8 ("ANNULÉ"), false);
    }
    else
    {
        drawChip (g, right.removeFromRight ((float) undoWidth).withSizeKeepingCentre ((float) undoWidth - 10.0f, 28.0f), "Annuler", theme::red);
        drawChip (g, right.removeFromRight ((float) openWidth).withSizeKeepingCentre ((float) openWidth - 10.0f, 28.0f), "Ouvrir", theme::text);
    }

    auto text = r.withTrimmedLeft (36.0f).reduced (0.0f, 8.0f);
    auto top = text.removeFromTop (20.0f);

    g.setFont (theme::mono (12.0f));
    g.setColour (theme::textDim);
    const auto date = theme::formatDate (e.date);
    g.drawText (date, top, juce::Justification::centredLeft);
    top.removeFromLeft (juce::GlyphArrangement::getStringWidth (theme::mono (12.0f), date) + 14.0f);

    g.setFont (theme::bold (13.5f));
    g.setColour (e.undone ? theme::textDim : theme::text);
    juce::String summary = juce::String (e.files.size()) + juce::String::fromUTF8 (" sons copiés  ·  ") + theme::formatBytes (e.bytes);
    if (e.interrupted)
        summary << juce::String::fromUTF8 ("  ·  interrompue");
    g.drawText (summary, top, juce::Justification::centredLeft, true);

    g.setFont (theme::body (11.5f));
    g.setColour (theme::textDim);
    g.drawText (e.output, text.withTrimmedTop (4.0f), juce::Justification::topLeft, true);
}

void JournalPage::listBoxItemClicked (int row, const juce::MouseEvent& ev)
{
    const auto& journal = state.getJournal();
    if (! juce::isPositiveAndBelow (row, (int) journal.size()))
        return;

    const auto& e = journal[(size_t) row];
    if (e.undone)
        return;

    const auto w = list.getVisibleRowWidth();
    if (ev.x > w - undoWidth)
        askUndo (e);
    else if (ev.x > w - undoWidth - openWidth)
        juce::File (e.output).startAsProcess();
}

void JournalPage::askUndo (const JournalEntry& e)
{
    const auto id = e.id;
    const auto text = juce::String::fromUTF8 ("Les ") + juce::String (e.files.size())
                    + juce::String::fromUTF8 (" fichiers copiés par cette création seront supprimés de :\n") + e.output
                    + juce::String::fromUTF8 ("\n\nVos dossiers d'origine ne sont pas touchés.");

    // Fenêtre de confirmation aux couleurs du plugin.
    auto* window = new juce::AlertWindow (juce::String::fromUTF8 ("Annuler cette création ?"), text, juce::MessageBoxIconType::NoIcon, this);
    window->setLookAndFeel (&getLookAndFeel());
    window->addButton (juce::String::fromUTF8 ("Supprimer les copies"), 1);
    window->addButton ("Garder", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<JournalPage> safe (this);
    window->enterModalState (true, juce::ModalCallbackFunction::create ([safe, id] (int result)
    {
        if (result != 1 || safe == nullptr)
            return;

        juce::String error;
        safe->message = safe->state.undo (id, error) ? juce::String::fromUTF8 ("Création annulée : les copies ont été supprimées.") : error;
        safe->repaint();
    }), true);
}

void JournalPage::resized()
{
    auto r = getLocalBounds().reduced (24, 16);
    r.removeFromTop (40);
    list.setBounds (r.withWidth (juce::jmin (900, r.getWidth())));
}

void JournalPage::paint (juce::Graphics& g)
{
    auto head = getLocalBounds().reduced (24, 16).removeFromTop (30).toFloat();
    g.setFont (theme::body (12.5f));
    g.setColour (message.isNotEmpty() ? theme::text : theme::textDim);
    g.drawText (message.isNotEmpty() ? message
                                     : juce::String::fromUTF8 ("Chaque bibliothèque propre créée est inscrite ici. « Annuler » supprime exactement les fichiers copiés."),
                head, juce::Justification::centredLeft, true);

    if (state.getJournal().empty())
    {
        g.setColour (theme::textDim);
        g.setFont (theme::body());
        g.drawFittedText (juce::String::fromUTF8 ("Aucune bibliothèque créée pour l'instant.\nPage Tri : « Créer la bibliothèque propre… »."),
                          list.getBounds(), juce::Justification::centred, 3);
    }
}
