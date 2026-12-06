#include "CreateLibraryPanel.h"

using namespace dko;

namespace
{
    constexpr int boxWidth = 600, boxHeight = 500;

    juce::File defaultOutput()
    {
        return juce::File::getSpecialLocation (juce::File::userMusicDirectory)
                   .getChildFile (juce::String::fromUTF8 ("Bibliothèque propre (Drumkit Organizer)"));
    }
}

CreateLibraryPanel::CreateLibraryPanel (AppState& s) : state (s)
{
    setWantsKeyboardFocus (true);

    chooseButton.onClick = [this] { chooseFolder(); };
    cancelButton.onClick = [this] { close(); };
    closeButton.onClick = [this] { close(); };
    stopButton.onClick = [this] { state.stopLibrary(); };
    openButton.onClick = [this] { output.startAsProcess(); };

    theme::makePrimary (createButton);
    createButton.onClick = [this]
    {
        if (state.startLibrary (output))
        {
            step = Step::copying;
            startTimerHz (15);
            resized();
            repaint();
        }
        else
        {
            updatePlan();
        }
    };

    for (auto* b : { &chooseButton, &cancelButton, &createButton, &stopButton, &openButton, &closeButton })
        addChildComponent (b);

    state.addChangeListener (this);
}

CreateLibraryPanel::~CreateLibraryPanel()
{
    state.removeChangeListener (this);
}

void CreateLibraryPanel::open()
{
    const auto saved = state.getSettings().outputFolder;
    output = saved.isNotEmpty() ? juce::File (saved) : defaultOutput();
    step = state.isBuilding() ? Step::copying : Step::setup;
    if (step == Step::copying)
        startTimerHz (15);

    updatePlan();
    setVisible (true);
    toFront (true);
    grabKeyboardFocus();
}

void CreateLibraryPanel::close()
{
    if (step == Step::copying)
        return;   // on attend la fin (ou l'interruption) de la copie

    setVisible (false);
    if (onClose)
        onClose();
}

void CreateLibraryPanel::updatePlan()
{
    plan = state.planLibrary (output);
    hasPlan = true;

    const auto n = (int) plan.toCopy.size();
    createButton.setButtonText (n > 0 ? juce::String::fromUTF8 ("Créer (") + juce::String (n) + " sons)"
                                      : juce::String::fromUTF8 ("Rien de nouveau à copier"));
    createButton.setEnabled (plan.problem.isEmpty() && n > 0 && ! state.isScanning());
    resized();
    repaint();
}

void CreateLibraryPanel::chooseFolder()
{
    chooser = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 ("Dossier de la bibliothèque propre"),
                                                   output.getParentDirectory());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [this] (const juce::FileChooser& fc)
                          {
                              if (fc.getResult() != juce::File())
                              {
                                  output = fc.getResult();
                                  updatePlan();
                              }
                          });
}

void CreateLibraryPanel::changeListenerCallback (juce::ChangeBroadcaster*)
{
    if (! isVisible())
        return;

    if (step == Step::copying && ! state.isBuilding())
    {
        stopTimer();
        step = Step::done;
        resized();
    }
    else if (step == Step::setup)
    {
        updatePlan();
    }

    repaint();
}

void CreateLibraryPanel::timerCallback()
{
    repaint (box);
}

void CreateLibraryPanel::mouseDown (const juce::MouseEvent& e)
{
    if (! box.contains (e.getPosition()))
        close();
}

bool CreateLibraryPanel::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        close();
        return true;
    }
    return true;   // la fenêtre garde le clavier tant qu'elle est ouverte
}

void CreateLibraryPanel::resized()
{
    box = getLocalBounds().withSizeKeepingCentre (juce::jmin (boxWidth, getWidth() - 40), juce::jmin (boxHeight, getHeight() - 40));
    auto inner = box.reduced (28, 24);

    for (auto* b : { &chooseButton, &cancelButton, &createButton, &stopButton, &openButton, &closeButton })
        b->setVisible (false);

    auto buttons = inner.removeFromBottom (36);

    if (step == Step::setup)
    {
        createButton.setBounds (buttons.removeFromRight (220));
        buttons.removeFromRight (10);
        cancelButton.setBounds (buttons.removeFromRight (110));
        chooseButton.setBounds (juce::Rectangle<int> (inner.getRight() - 100, inner.getY() + 100, 100, 30));
        for (auto* b : { &createButton, &cancelButton, &chooseButton })
            b->setVisible (true);
    }
    else if (step == Step::copying)
    {
        stopButton.setBounds (buttons.removeFromRight (140));
        stopButton.setVisible (true);
    }
    else
    {
        closeButton.setBounds (buttons.removeFromRight (110));
        buttons.removeFromRight (10);
        openButton.setBounds (buttons.removeFromRight (170));
        theme::makePrimary (openButton);
        closeButton.setVisible (true);
        openButton.setVisible (true);
    }
}

void CreateLibraryPanel::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.6f));

    const auto b = box.toFloat();
    g.setColour (juce::Colour (0xff15161b));
    g.fillRoundedRectangle (b, theme::mediaRadius);
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.drawRoundedRectangle (b.reduced (0.5f), theme::mediaRadius, 1.0f);

    auto inner = box.reduced (28, 24).toFloat();

    g.setColour (theme::text);
    g.setFont (theme::title (20.0f));
    g.drawText (juce::String::fromUTF8 ("Créer la bibliothèque propre"), inner.removeFromTop (28.0f), juce::Justification::centredLeft);

    g.setColour (theme::textDim);
    g.setFont (theme::body (12.5f));
    g.drawFittedText (juce::String::fromUTF8 ("Un exemplaire de chaque son est copié dans un nouveau dossier, avec un dossier par catégorie. "
                                              "Vos dossiers d'origine ne sont jamais modifiés."),
                      inner.removeFromTop (40.0f).toNearestInt(), juce::Justification::topLeft, 2, 1.0f);
    inner.removeFromTop (14.0f);

    // Dossier de sortie.
    g.setFont (theme::label());
    g.setColour (theme::textDim);
    g.drawText (juce::String::fromUTF8 ("DOSSIER DE SORTIE"), inner.removeFromTop (16.0f), juce::Justification::centredLeft);
    auto folderRow = inner.removeFromTop (34.0f);
    g.setColour (theme::background);
    g.fillRoundedRectangle (folderRow.withTrimmedRight (110.0f), theme::smallRadius);
    g.setFont (theme::mono (11.5f));
    g.setColour (theme::text);
    g.drawText (output.getFullPathName(), folderRow.withTrimmedRight (116.0f).reduced (10.0f, 0.0f), juce::Justification::centredLeft, true);
    inner.removeFromTop (18.0f);

    if (step == Step::setup && hasPlan)
    {
        const auto line = [&] (const juce::String& label, const juce::String& value, juce::Colour colour)
        {
            auto row = inner.removeFromTop (24.0f);
            g.setFont (theme::label());
            g.setColour (theme::textDim);
            g.drawText (label, row, juce::Justification::centredLeft);
            g.setFont (theme::mono (14.0f));
            g.setColour (colour);
            g.drawText (value, row, juce::Justification::centredRight);
        };

        line (juce::String::fromUTF8 ("SONS COPIÉS"), juce::String ((int) plan.toCopy.size()), theme::accent);
        if (plan.alreadyThere > 0)
            line (juce::String::fromUTF8 ("DÉJÀ DANS CETTE BIBLIOTHÈQUE"), juce::String (plan.alreadyThere), theme::text);
        line (juce::String::fromUTF8 ("DOUBLONS LAISSÉS DE CÔTÉ"), juce::String (plan.duplicatesLeftOut), theme::text);
        line (juce::String::fromUTF8 ("PLACE NÉCESSAIRE"),
              theme::formatBytes (plan.bytesNeeded) + (plan.bytesFree >= 0 ? "  /  " + theme::formatBytes (plan.bytesFree) + " libres" : juce::String()),
              theme::text);

        // Répartition par catégorie, en une ligne.
        juce::String perCategory;
        for (int c = 0; c < Category::count; ++c)
            if (plan.perCategory[(size_t) c] > 0)
                perCategory << (perCategory.isEmpty() ? "" : "   ") << Category::name (c) << " " << plan.perCategory[(size_t) c];
        g.setFont (theme::body (11.5f));
        g.setColour (theme::textDim);
        g.drawFittedText (perCategory, inner.removeFromTop (34.0f).toNearestInt(), juce::Justification::centredLeft, 2);
        inner.removeFromTop (6.0f);

        const auto warn = [&] (juce::Colour colour, const juce::String& text)
        {
            auto row = inner.removeFromTop (22.0f);
            theme::drawLed (g, { row.getX() + 4.0f, row.getCentreY() }, colour);
            g.setFont (theme::body (12.0f));
            g.setColour (colour == theme::red ? theme::red : theme::text);
            g.drawText (text, row.withTrimmedLeft (16.0f), juce::Justification::centredLeft, true);
        };

        if (plan.unverifiedGroups > 0)
            warn (theme::amber, juce::String (plan.unverifiedGroups)
                                    + juce::String::fromUTF8 (" groupe(s) de doublons non vérifié(s) : la version conseillée sera prise."));
        if (const auto unsure = state.countUnsureInLibrary(); unsure > 0)
            warn (theme::amber, juce::String (unsure) + juce::String::fromUTF8 (" son(s) « à vérifier » iront dans la catégorie suggérée."));
        if (plan.unreadable > 0)
            warn (theme::textDim, juce::String (plan.unreadable) + juce::String::fromUTF8 (" fichier(s) illisible(s) ignoré(s)."));
        if (state.isScanning())
            warn (theme::amber, juce::String::fromUTF8 ("Scan en cours : attendez la fin pour créer."));
        if (plan.problem.isNotEmpty())
            warn (theme::red, plan.problem);
    }
    else if (step == Step::copying)
    {
        const auto& progress = state.getBuildProgress();
        const auto done = progress.done.load(), total = juce::jmax (1, progress.total.load());

        g.setFont (theme::mono (22.0f));
        g.setColour (theme::text);
        g.drawText (juce::String (done) + " / " + juce::String (progress.total.load()), inner.removeFromTop (34.0f), juce::Justification::centredLeft);

        auto bar = inner.removeFromTop (6.0f);
        g.setColour (theme::accent.withAlpha (0.15f));
        g.fillRoundedRectangle (bar, 2.0f);
        g.setColour (theme::accent);
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * (float) done / (float) total), 2.0f);
        inner.removeFromTop (14.0f);

        g.setFont (theme::body (12.0f));
        g.setColour (theme::textDim);
        g.drawText (juce::String::fromUTF8 ("Copie en cours. « Interrompre » s'arrête proprement entre deux fichiers ; ce qui est copié reste annulable dans le Journal."),
                    inner.removeFromTop (40.0f), juce::Justification::topLeft, true);
    }
    else if (const auto* entry = state.lastBuild())
    {
        theme::drawLedLabel (g, inner.getX(), inner.getY() + 10.0f, entry->interrupted ? theme::amber : theme::accent,
                             entry->interrupted ? juce::String::fromUTF8 ("COPIE INTERROMPUE") : juce::String::fromUTF8 ("BIBLIOTHÈQUE CRÉÉE"));
        inner.removeFromTop (30.0f);
        g.setFont (theme::mono (22.0f));
        g.setColour (theme::text);
        g.drawText (juce::String (entry->files.size()) + juce::String::fromUTF8 (" sons copiés  ·  ") + theme::formatBytes (entry->bytes),
                    inner.removeFromTop (34.0f), juce::Justification::centredLeft);
        g.setFont (theme::body (12.0f));
        g.setColour (theme::textDim);
        g.drawFittedText (juce::String::fromUTF8 ("Cette création est inscrite au Journal : « Annuler » y supprime exactement ces copies. "
                                                  "Après un nouveau scan, recréer dans le même dossier n'ajoute que les nouveaux sons."),
                          inner.removeFromTop (44.0f).toNearestInt(), juce::Justification::topLeft, 3);
    }
    else
    {
        g.setFont (theme::body (12.0f));
        g.setColour (theme::textDim);
        g.drawText (juce::String::fromUTF8 ("Aucun fichier n'a été copié."), inner.removeFromTop (30.0f), juce::Justification::centredLeft);
    }
}
