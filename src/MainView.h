#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "ui/Theme.h"
#include "ui/Widgets.h"
#include "ui/Layout.h"
#include "ui/TrackColumn.h"
#include "ui/MapPage.h"
#include "ui/SequencerPage.h"
#include "ui/LibrarySpace.h"
#include "ui/CreateLibraryPanel.h"
#include "ui/SampleEditor.h"
#include "ui/TrackSettings.h"
#include "ui/LayersWindow.h"
#include "ui/MutationWindow.h"

class PluginProcessor;

// Tout le contenu de la fenêtre, dessiné à la taille de référence (layout::designWidth × designHeight).
// Barre du haut : logo, onglets Carte / Séquenceur, lecture, tempo, synchro Ableton, kit
// (charger, enregistrer), recherche, bouton Bibliothèque avec pastille, réglages.
// Dessous : la colonne des pistes et l'écran choisi, ou l'espace Bibliothèque.
// Par-dessus : écran de chargement, fenêtre « Quoi de neuf », création de la bibliothèque propre.
class Workspace final : public juce::Component,
                        private juce::ChangeListener,
                        private juce::Timer
{
public:
    explicit Workspace (PluginProcessor&);
    ~Workspace() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void mouseDown (const juce::MouseEvent&) override;

    enum class Tab { map, sequencer };
    void showTab (Tab);
    void openLibrary (LibrarySpace::Page);
    void closeLibrary();
    void showWhatsNew();
    void openSampleEditor (int track);
    void openTrackSettings (int track);
    void openLayers (int track);
    void openMutation (int track, bool wholeKit = false);
    void showDock (int track);
    void hideDock();

    // 3.3.1 : zoom de toute la fenêtre (liste en bas à droite) et zoom par défaut à l'ouverture.
    std::function<void (float)> onZoom;
    void showZoom (float);

    class TabBar;
    class TempoBox;
    class SyncSwitch;
    class LibraryButton;
    class Splash;
    class WhatsNew;
    class Dock;
    class HelpPanel;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void saveKit();
    void loadKit();
    void renameKit();
    void togglePlay();
    void releaseKeyboard (juce::Component&);
    void copyPattern();
    void pastePattern();

    PluginProcessor& processor;
    AppState& state;
    KitModel& kit;
    Tab tab = Tab::map;
    bool libraryOpen = false;

    TrackColumn column;
    MapPage mapPage;
    SequencerPage sequencerPage;
    LibrarySpace library;
    CreateLibraryPanel createPanel;

    std::unique_ptr<TabBar> tabs;
    widgets::IconButton playButton { 8 }, searchButton { 17 }, settingsButton { 6 };
    std::unique_ptr<TempoBox> tempo;
    std::unique_ptr<SyncSwitch> syncSwitch;
    std::unique_ptr<LibraryButton> libraryButton;
    juce::TextButton kitName, loadButton { "Charger" }, saveButton { "Enregistrer" };
    std::unique_ptr<Splash> splash;
    std::unique_ptr<WhatsNew> whatsNew;
    std::unique_ptr<SampleEditor> sampleEditor;
    std::unique_ptr<TrackSettings> trackSettings;
    std::unique_ptr<LayersWindow> layersWindow;
    std::unique_ptr<MutationWindow> mutation;
    std::unique_ptr<Dock> dock;
    std::unique_ptr<HelpPanel> help;            // aide au survol, fixe en bas à gauche (comme la Vue d'aide d'Ableton)                  // Carte : ligne du séquenceur de la piste qui vient de recevoir un son
    std::unique_ptr<juce::FileChooser> chooser;
    juce::ComboBox zoomBox;

    std::vector<std::pair<int, std::vector<float>>> clipboard;   // pattern copié : (id de piste, cases)
    juce::Rectangle<int> topBar, kitArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Workspace)
};

// La fenêtre du plugin : contient Workspace, mis à l'échelle d'un bloc quand on la redimensionne
// (proportions fixes : tout grandit ou rétrécit ensemble, sans chevauchement).
class MainView final : public juce::AudioProcessorEditor
{
public:
    explicit MainView (PluginProcessor&);
    ~MainView() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    PluginProcessor& processor;
    theme::LookAndFeel lookAndFeel;
    std::unique_ptr<Workspace> workspace;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainView)
};
