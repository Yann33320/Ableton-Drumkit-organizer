#include "SettingsPage.h"

namespace
{
    void drawBlock (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title, const juce::String& text)
    {
        g.setColour (theme::panel);
        g.fillRoundedRectangle (r.toFloat(), theme::radius);
        g.setColour (theme::border);
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), theme::radius, 1.0f);

        auto inner = r.reduced (18, 14);
        g.setColour (theme::text);
        g.setFont (theme::title (15.0f));
        g.drawText (title, inner.removeFromTop (20), juce::Justification::centredLeft);
        g.setColour (theme::textDim);
        g.setFont (theme::body (12.0f));
        g.drawFittedText (text, inner.removeFromTop (34), juce::Justification::topLeft, 2);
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

    fullScanButton.onClick = [this] { state.fullScan(); };
    addAndMakeVisible (fullScanButton);

    updateText = "v" + juce::String (JucePlugin_VersionString);
    updateButton.onClick = [this]
    {
        if (downloadedUpdate.existsAsFile())
            downloadedUpdate.revealToUser();
        else if (updateButton.getProperties()["canDownload"])
            updateChecker.downloadUpdate();
        else
            updateChecker.checkForUpdate();
    };
    addAndMakeVisible (updateButton);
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
        downloadedUpdate.revealToUser();
        updateButton.setButtonText (juce::String::fromUTF8 ("Afficher le fichier"));
        updateText = juce::String::fromUTF8 ("Téléchargé. Fermez Ableton puis installez (voir le guide).");
    }
    else if (! busy)
        updateButton.setButtonText (juce::String::fromUTF8 ("Vérifier les mises à jour"));

    repaint();
}

void SettingsPage::resized()
{
    auto r = getLocalBounds().reduced (24).withWidth (juce::jmin (680, getWidth() - 48));

    detectionBlock = r.removeFromTop (150);
    r.removeFromTop (14);
    scanBlock = r.removeFromTop (110);
    r.removeFromTop (14);
    updateBlock = r.removeFromTop (110);

    auto d = detectionBlock.reduced (18, 14).withTrimmedTop (60);
    auto sliderRow = d.removeFromTop (30);
    sliderRow.removeFromRight (70);
    threshold.setBounds (sliderRow);
    reduceAnimations.setBounds (d.removeFromTop (30).withWidth (260));

    fullScanButton.setBounds (scanBlock.reduced (18, 14).removeFromBottom (32).withWidth (220));
    updateButton.setBounds (updateBlock.reduced (18, 14).removeFromBottom (32).withWidth (220));
}

void SettingsPage::paint (juce::Graphics& g)
{
    drawBlock (g, detectionBlock, juce::String::fromUTF8 ("Détection"),
               juce::String::fromUTF8 ("Seuil des quasi-doublons : plus il est haut, moins il y a d'alertes. 90 % par défaut."));

    auto value = threshold.getBounds().withX (threshold.getRight() + 12).withWidth (60);
    g.setColour (theme::lime);
    g.setFont (theme::mono (15.0f));
    g.drawText (juce::String ((int) threshold.getValue()) + " %", value, juce::Justification::centredLeft);

    drawBlock (g, scanBlock, "Scan complet",
               juce::String::fromUTF8 ("Oublie le cache et réanalyse tous les fichiers. Utile seulement si un résultat semble faux ; "
                                       "le bouton Actualiser suffit d'habitude."));

    drawBlock (g, updateBlock, juce::String::fromUTF8 ("Mises à jour"), updateText);
}
