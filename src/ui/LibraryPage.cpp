#include "LibraryPage.h"

using namespace dko;

namespace
{
    constexpr int rowHeight = 44;
    constexpr int pad = 24;

    struct Summary { int files = 0, kits = 0, unreadable = 0; juce::int64 bytes = 0; };

    Summary summarise (const ScanResults* r, const juce::String& onlyFolder = {})
    {
        Summary s;
        if (r == nullptr)
            return s;

        std::set<juce::String> kits;
        for (auto& sound : r->sounds)
        {
            if (onlyFolder.isNotEmpty() && ! juce::File (sound.path).isAChildOf (juce::File (onlyFolder)))
                continue;

            ++s.files;
            s.bytes += sound.fileSize;
            if (! sound.readable)
                ++s.unreadable;
            kits.insert (juce::File (sound.path).getParentDirectory().getFullPathName());
        }

        s.kits = (int) kits.size();
        return s;
    }
}

LibraryPage::FolderRow::FolderRow (LibraryPage& o, juce::String p) : owner (o), path (std::move (p))
{
    removeButton.setTooltip (juce::String::fromUTF8 ("Retirer de la liste (rien n'est supprimé sur le disque)"));
    removeButton.onClick = [this] { owner.state.removeFolder (path); };
    addAndMakeVisible (removeButton);
}

void LibraryPage::FolderRow::resized()
{
    removeButton.setBounds (getLocalBounds().removeFromRight (40).reduced (6, 9));
}

void LibraryPage::FolderRow::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (theme::panel);
    g.fillRoundedRectangle (r.reduced (0.0f, 2.0f), theme::smallRadius);

    const auto& changes = owner.state.getChanges();
    const auto results = owner.state.getResults();
    const auto missing = ! juce::File (path).isDirectory();
    const auto changed = changes.changedFolders.contains (path);

    const auto colour = missing ? theme::red : changed ? theme::amber : theme::lime;
    const juce::String status = missing ? "INTROUVABLE" : changed ? juce::String::fromUTF8 ("À ACTUALISER") : juce::String::fromUTF8 ("À JOUR");

    theme::drawLed (g, { 20.0f, r.getCentreY() }, colour);

    const auto summary = summarise (results.get(), path);
    const auto right = r.getRight() - 48.0f;

    g.setFont (theme::mono (12.0f));
    g.setColour (theme::textDim);
    const auto count = juce::String (summary.files) + " sons";
    g.drawText (count, juce::Rectangle<float> (right - 110.0f, 0.0f, 110.0f, r.getHeight()), juce::Justification::centredRight);

    g.setFont (theme::label());
    g.setColour (colour);
    g.drawText (status, juce::Rectangle<float> (right - 230.0f, 0.0f, 110.0f, r.getHeight()), juce::Justification::centredRight);

    const juce::File f (path);
    auto textArea = juce::Rectangle<float> (36.0f, 0.0f, right - 240.0f - 36.0f, r.getHeight());
    g.setColour (theme::text);
    g.setFont (theme::bold (13.0f));
    g.drawText (f.getFileName(), textArea.removeFromTop (r.getHeight() * 0.55f).withTrimmedTop (4.0f), juce::Justification::bottomLeft, true);
    g.setColour (theme::textDim);
    g.setFont (theme::body (11.5f));
    g.drawText (f.getParentDirectory().getFullPathName(), textArea, juce::Justification::topLeft, true);
}

//==============================================================================
LibraryPage::LibraryPage (AppState& s) : state (s)
{
    addButton.onClick = [this] { chooseFolder(); };
    chooseButton.onClick = [this] { chooseFolder(); };
    refreshButton.onClick = [this] { state.refresh(); };
    theme::makePrimary (chooseButton);
    theme::makePrimary (refreshButton);
    refreshButton.setTooltip (juce::String::fromUTF8 ("Relit seulement les fichiers ajoutés, modifiés ou supprimés"));

    addAndMakeVisible (addButton);
    addChildComponent (chooseButton);
    addAndMakeVisible (refreshButton);

    state.addChangeListener (this);
    rebuildRows();
}

LibraryPage::~LibraryPage()
{
    state.removeChangeListener (this);
}

void LibraryPage::changeListenerCallback (juce::ChangeBroadcaster*)
{
    juce::StringArray current;
    for (auto* r : rows)
        current.add (r->path);

    if (current != state.getSettings().folders)
        rebuildRows();

    refreshButton.setEnabled (! state.isScanning());
    for (auto* r : rows)
        r->repaint();
    repaint();
}

void LibraryPage::rebuildRows()
{
    rows.clear();
    for (auto& f : state.getSettings().folders)
        addAndMakeVisible (rows.add (new FolderRow (*this, f)));

    const auto empty = rows.isEmpty();
    chooseButton.setVisible (empty);
    addButton.setVisible (! empty);
    refreshButton.setVisible (! empty);
    resized();
}

void LibraryPage::chooseFolder()
{
    chooser = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 ("Choisir un dossier de samples"),
                                                   juce::File::getSpecialLocation (juce::File::userMusicDirectory));
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [this] (const juce::FileChooser& fc)
                          {
                              for (auto& f : fc.getResults())
                                  state.addFolder (f);
                          });
}

void LibraryPage::filesDropped (const juce::StringArray& files, int, int)
{
    dragging = false;
    for (auto& path : files)
    {
        const juce::File f (path);
        state.addFolder (f.isDirectory() ? f : f.getParentDirectory());
    }
    repaint();
}

void LibraryPage::resized()
{
    auto r = getLocalBounds().reduced (pad);

    if (rows.isEmpty())
    {
        emptyArea = r.withSizeKeepingCentre (juce::jmin (420, r.getWidth()), 260);
        chooseButton.setBounds (emptyArea.withSizeKeepingCentre (190, 36).translated (0, 62));
        return;
    }

    summaryArea = r.removeFromTop (84);
    r.removeFromTop (20);

    auto header = r.removeFromTop (32);
    addButton.setBounds (header.removeFromRight (170).withSizeKeepingCentre (170, 30));
    r.removeFromTop (8);

    auto bottom = r.removeFromBottom (44);
    refreshButton.setBounds (bottom.removeFromLeft (150).withSizeKeepingCentre (150, 34));

    listArea = r;
    auto list = r;
    for (auto* row : rows)
        row->setBounds (list.removeFromTop (rowHeight));
}

void LibraryPage::paint (juce::Graphics& g)
{
    if (rows.isEmpty())
    {
        // Premier lancement : un grand pad vide en pointillés.
        auto pad_ = emptyArea.toFloat();
        juce::Path outline;
        outline.addRoundedRectangle (pad_, theme::radius);
        juce::Path dashed;
        const float dashes[] = { 6.0f, 5.0f };
        juce::PathStrokeType (1.5f).createDashedStroke (dashed, outline, dashes, 2);
        g.setColour (dragging ? theme::lime : theme::border.brighter (0.3f));
        g.fillPath (dashed);

        if (dragging)
        {
            g.setColour (theme::lime.withAlpha (0.06f));
            g.fillRoundedRectangle (pad_, theme::radius);
        }

        theme::drawLogo (g, juce::Rectangle<float> (44.0f, 44.0f).withCentre (pad_.getCentre().translated (0.0f, -70.0f)));

        g.setColour (theme::text);
        g.setFont (theme::title (19.0f));
        g.drawText (juce::String::fromUTF8 ("Choisissez un dossier de samples"),
                    pad_.withSizeKeepingCentre (pad_.getWidth(), 30.0f).translated (0.0f, -8.0f), juce::Justification::centred);
        g.setColour (theme::textDim);
        g.setFont (theme::body());
        g.drawText (juce::String::fromUTF8 ("ou glissez-le dans cette fenêtre. Rien n'est modifié sur le disque."),
                    pad_.withSizeKeepingCentre (pad_.getWidth(), 20.0f).translated (0.0f, 20.0f), juce::Justification::centred);
        return;
    }

    // Résumé en quatre cases, chiffres façon afficheur.
    const auto results = state.getResults();
    const auto s = summarise (results.get());
    const juce::String values[] = { juce::String (s.files), juce::String (s.kits), theme::formatBytes (s.bytes),
                                    theme::formatDate (state.getSettings().lastScan) };
    const juce::String labels[] = { "SONS", "KITS (DOSSIERS)", "TAILLE TOTALE", "DERNIER SCAN" };

    auto cards = summaryArea;
    const auto cardWidth = (cards.getWidth() - 3 * 12) / 4;

    for (int i = 0; i < 4; ++i)
    {
        auto card = cards.removeFromLeft (cardWidth).toFloat();
        cards.removeFromLeft (12);

        g.setColour (theme::panel);
        g.fillRoundedRectangle (card, theme::radius);
        g.setColour (theme::border);
        g.drawRoundedRectangle (card.reduced (0.5f), theme::radius, 1.0f);

        auto inner = card.reduced (14.0f, 12.0f);
        g.setFont (theme::label());
        g.setColour (theme::textDim);
        g.drawText (labels[i], inner.removeFromTop (14.0f), juce::Justification::topLeft);
        g.setFont (theme::mono (i == 3 ? 15.0f : 22.0f));
        g.setColour (theme::text);
        g.drawText (values[i], inner, juce::Justification::bottomLeft, true);
    }

    auto header = listArea.withHeight (32).translated (0, -40).toFloat();
    g.setFont (theme::title (16.0f));
    g.setColour (theme::text);
    g.drawText ("Dossiers de samples", header, juce::Justification::centredLeft);

    // Ligne d'information sous la liste.
    auto info = listArea.withTop (listArea.getY() + rows.size() * rowHeight + 8).withHeight (40).toFloat();
    g.setFont (theme::body (12.0f));
    g.setColour (theme::textDim);
    juce::String text = juce::String::fromUTF8 ("Glissez un dossier ici pour l'ajouter. Les fichiers d'origine sont seulement lus, jamais modifiés.");
    if (s.unreadable > 0)
        text << "\n" << s.unreadable << juce::String::fromUTF8 (" fichier(s) illisible(s) ignoré(s).");
    g.drawFittedText (text, info.toNearestInt(), juce::Justification::topLeft, 2);

    if (dragging)
    {
        g.setColour (theme::lime);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (4.0f), theme::radius, 2.0f);
    }

    // À côté du bouton Actualiser : ce qu'il va faire.
    g.setFont (theme::body (12.0f));
    g.setColour (theme::textDim);
    const auto& changes = state.getChanges();
    juce::String hint = changes.any()
        ? juce::String (changes.added) + " nouveau(x), " + juce::String (changes.modified) + juce::String::fromUTF8 (" modifié(s), ")
              + juce::String (changes.removed) + juce::String::fromUTF8 (" supprimé(s) depuis le dernier scan")
        : juce::String::fromUTF8 ("Ne relit que ce qui a changé. Scan complet : page Réglages.");
    g.drawText (hint, refreshButton.getBounds().withX (refreshButton.getRight() + 14).withWidth (getWidth()).toFloat(),
                juce::Justification::centredLeft);
}
