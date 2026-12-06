#include "SettingsPage.h"
#include "../SelfUpdate.h"

namespace
{
    void drawBlock (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title, const juce::String& text)
    {
        theme::drawLine (g, r.toFloat());

        auto inner = r.reduced (18, 14);
        g.setColour (theme::text);
        g.setFont (theme::title (15.0f));
        g.drawText (title, inner.removeFromTop (20), juce::Justification::centredLeft);
        g.setColour (theme::textDim);
        g.setFont (theme::body (12.0f));
        g.drawFittedText (text, inner.removeFromTop (34), juce::Justification::topLeft, 2, 1.0f);
    }
}

SettingsPage::SettingsPage (AppState& s) : state (s)
{
    threshold.setRange (70.0, 100.0, 1.0);
    threshold.setValue (state.getSettings().threshold, juce::dontSendNotification);
    threshold.onDragEnd = [this] { state.setThreshold ((float) threshold.getValue()); };
    threshold.onValueChange = [this] { repaint(); };
    addAndMakeVisible (threshold);

    reduceAnimations.setToggleState (state.getSettings().reduceAnimations, juce::dontSendNotification);
    reduceAnimations.onClick = [this] { state.setReduceAnimations (reduceAnimations.getToggleState()); };
    addAndMakeVisible (reduceAnimations);

    uiSounds.setToggleState (state.getSettings().uiSounds, juce::dontSendNotification);
    uiSounds.onClick = [this] { state.setUiSounds (uiSounds.getToggleState()); };
    addAndMakeVisible (uiSounds);

    fullScanButton.onClick = [this] { state.fullScan(); };
    addAndMakeVisible (fullScanButton);

    categoriesButton.setTooltip (juce::String::fromUTF8 ("Ouvre le fichier texte des catégories (une ligne par catégorie)"));
    genresButton.setTooltip (juce::String::fromUTF8 ("Ouvre le fichier texte des genres (une ligne par genre)"));
    reloadButton.setTooltip (juce::String::fromUTF8 ("Relit les deux fichiers et refait les suggestions du Tri"));
    categoriesButton.onClick = [this] { state.keywordsFile (false).startAsProcess(); };
    genresButton.onClick = [this] { state.keywordsFile (true).startAsProcess(); };
    reloadButton.onClick = [this] { state.reloadKeywords(); };
    for (auto* b : { &categoriesButton, &genresButton, &reloadButton })
        addAndMakeVisible (b);

    updateText = "v" + juce::String (JucePlugin_VersionString);
    updateButton.onClick = [this]
    {
        if (downloadedUpdate.existsAsFile())
            confirmInstall();
        else if (updateButton.getProperties()["canDownload"])
            updateChecker.downloadUpdate();
        else
            updateChecker.checkForUpdate();
    };
    addAndMakeVisible (updateButton);

    whatsNewButton.setTooltip (juce::String::fromUTF8 ("Revoir les nouveautés de cette version"));
    whatsNewButton.onClick = [this] { if (onWhatsNew) onWhatsNew(); };
    addAndMakeVisible (whatsNewButton);
    updateChecker.onStatusChanged = [this] (const UpdateChecker::Status& st) { showUpdateStatus (st); };

    state.addChangeListener (this);
    changeListenerCallback (nullptr);
}

SettingsPage::~SettingsPage()
{
    state.removeChangeListener (this);
}

void SettingsPage::changeListenerCallback (juce::ChangeBroadcaster*)
{
    fullScanButton.setEnabled (! state.isScanning() && ! state.getSettings().folders.isEmpty());
    if (! threshold.isMouseButtonDown())
        threshold.setValue (state.getSettings().threshold, juce::dontSendNotification);
}

void SettingsPage::showUpdateStatus (const UpdateChecker::Status& s)
{
    using State = UpdateChecker::State;
    updateText = "v" + juce::String (JucePlugin_VersionString) + "  " + juce::String::fromUTF8 ("·") + "  " + s.message;

    const auto busy = s.state == State::checking || s.state == State::downloading;
    updateButton.setEnabled (! busy);
    updateButton.getProperties().set ("canDownload", s.state == State::available);

    if (s.state == State::available)
        updateButton.setButtonText (juce::String::fromUTF8 ("Télécharger v") + s.latestVersion);
    else if (s.state == State::downloaded)
    {
        downloadedUpdate = s.downloadedFile;
        downloadedVersion = s.latestVersion;
        updateButton.setButtonText (juce::String::fromUTF8 ("Installer la v") + s.latestVersion);
        updateText = juce::String::fromUTF8 ("v") + s.latestVersion + juce::String::fromUTF8 (" téléchargée. Cliquez sur Installer (il faudra ensuite fermer Ableton).");
    }
    else if (! busy)
        updateButton.setButtonText (juce::String::fromUTF8 ("Vérifier les mises à jour"));

    repaint();
}

void SettingsPage::confirmInstall()
{
   #if JUCE_WINDOWS
    const auto how = juce::String::fromUTF8 ("Windows va demander une autorisation (le plugin est dans Program Files). ");
   #else
    const auto how = juce::String::fromUTF8 ("Elle s'ouvre dans le Terminal. ");
   #endif
    const auto text = juce::String::fromUTF8 ("Une petite fenêtre d'installation va s'ouvrir. ") + how
                    + juce::String::fromUTF8 ("Enregistrez votre projet puis fermez Ableton : elle remplace alors le plugin "
                                              "et vous dit quand rouvrir Ableton. Vos sons et vos réglages ne sont pas touchés.");

    auto* window = new juce::AlertWindow (juce::String::fromUTF8 ("Installer la v") + downloadedVersion + " ?", text,
                                          juce::MessageBoxIconType::NoIcon, this);
    window->setLookAndFeel (&getLookAndFeel());
    window->addButton ("Installer", 1);
    window->addButton ("Plus tard", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<SettingsPage> safe (this);
    window->enterModalState (true, juce::ModalCallbackFunction::create ([safe] (int result)
    {
        if (result != 1 || safe == nullptr)
            return;

        juce::String error;
        if (SelfUpdate::launchInstaller (safe->downloadedUpdate, safe->downloadedVersion, error))
            safe->updateText = juce::String::fromUTF8 ("Installation lancée : fermez Ableton, puis suivez la fenêtre d'installation.");
        else
            safe->updateText = error;
        safe->repaint();
    }), true);
}

void SettingsPage::resized()
{
    // Deux colonnes si la fenêtre est assez large, sinon une seule.
    auto r = getLocalBounds().reduced (24);
    const auto twoColumns = r.getWidth() >= 900;
    auto left = twoColumns ? r.removeFromLeft ((r.getWidth() - 16) / 2) : r.withWidth (juce::jmin (680, r.getWidth()));
    if (twoColumns)
        r.removeFromLeft (16);
    auto right = twoColumns ? r : left;

    detectionBlock = left.removeFromTop (170);
    left.removeFromTop (14);
    sortBlock = left.removeFromTop (120);
    left.removeFromTop (14);
    if (! twoColumns)
        right = left;
    scanBlock = right.removeFromTop (110);
    right.removeFromTop (14);
    updateBlock = right.removeFromTop (110);

    auto d = detectionBlock.reduced (18, 14).withTrimmedTop (56);
    auto sliderRow = d.removeFromTop (30);
    sliderRow.removeFromRight (70);
    threshold.setBounds (sliderRow);
    reduceAnimations.setBounds (d.removeFromTop (30).withWidth (260));
    uiSounds.setBounds (d.removeFromTop (30).withWidth (300));

    auto sortButtons = sortBlock.reduced (18, 14).removeFromBottom (32);
    categoriesButton.setBounds (sortButtons.removeFromLeft (190));
    sortButtons.removeFromLeft (8);
    genresButton.setBounds (sortButtons.removeFromLeft (170));
    sortButtons.removeFromLeft (8);
    reloadButton.setBounds (sortButtons.removeFromLeft (100));

    fullScanButton.setBounds (scanBlock.reduced (18, 14).removeFromBottom (32).withWidth (220));
    auto updateRow = updateBlock.reduced (18, 14).removeFromBottom (32);
    updateButton.setBounds (updateRow.removeFromLeft (220));
    updateRow.removeFromLeft (8);
    whatsNewButton.setBounds (updateRow.removeFromLeft (130));
}

void SettingsPage::paint (juce::Graphics& g)
{
    drawBlock (g, detectionBlock, juce::String::fromUTF8 ("Détection"),
               juce::String::fromUTF8 ("Seuil des quasi-doublons : plus il est haut, moins il y a d'alertes. 90 % par défaut."));

    auto value = threshold.getBounds().withX (threshold.getRight() + 12).withWidth (60);
    g.setColour (theme::accent);
    g.setFont (theme::mono (15.0f));
    g.drawText (juce::String ((int) threshold.getValue()) + " %", value, juce::Justification::centredLeft);

    drawBlock (g, sortBlock, "Tri",
               juce::String::fromUTF8 ("Les catégories et les genres sont devinés grâce à des mots-clés, dans deux fichiers texte modifiables. "
                                       "Après modification, cliquez sur Recharger."));

    drawBlock (g, scanBlock, "Scan complet",
               juce::String::fromUTF8 ("Oublie le cache et réanalyse tous les fichiers. Utile seulement si un résultat semble faux ; "
                                       "le bouton Actualiser suffit d'habitude."));

    drawBlock (g, updateBlock, juce::String::fromUTF8 ("Mises à jour"), updateText);
}
