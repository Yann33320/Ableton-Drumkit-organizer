#pragma once

#include <juce_events/juce_events.h>
#include "core/LibraryBuilder.h"
#include "core/Classifier.h"
#include "core/SoundMap.h"
#include "PreviewPlayer.h"

// Un son chargé pour l'affichage et l'écoute : l'audio, et le résumé de sa forme d'onde.
struct AudioClip
{
    juce::String path;
    juce::AudioBuffer<float> audio;     // au plus 60 s, à la fréquence du fichier
    double rate = 44100.0;
    double duration = 0.0;              // secondes
    double onset = 0.0;                 // début du son (après le silence initial), secondes
    std::vector<float> peaks;           // paires min/max, peaksPerSecond paires par seconde
    static constexpr int peaksPerSecond = 400;
    bool ok = false;
};

// La carte des sons calculée pour un résultat de scan donné.
struct MapData
{
    std::shared_ptr<const dko::ScanResults> source;
    std::vector<std::vector<float>> portraits;      // un par son de source->sounds
    std::vector<dko::SoundMap::Point> points;       // même ordre
};

// L'état de l'outil, partagé par toutes les pages : réglages, scan, résultats, décisions.
// Vit dans le processeur (le scan continue fenêtre fermée) ; tout se passe sur le fil de l'interface.
class AppState final : public juce::ChangeBroadcaster
{
public:
    explicit AppState (PreviewPlayer&);
    ~AppState() override;

    // Appelé à chaque ouverture de la fenêtre : affiche le dernier scan, puis vérifie
    // (sans analyser) si les dossiers ont changé. Ne lance jamais de scan tout seul.
    void windowOpened();

    const dko::Settings& getSettings() const                      { return settings; }
    std::shared_ptr<const dko::ScanResults> getResults() const    { return results; }
    const dko::ChangeReport& getChanges() const                   { return changes; }
    bool isScanning() const                                       { return scanner.isBusy(); }
    const dko::ScanEngine::Progress& getProgress() const          { return scanner.getProgress(); }

    // Dossiers et scan
    void addFolder (const juce::File&);
    void removeFolder (const juce::String&);
    void refresh();
    void fullScan();

    // Réglages
    void setThreshold (float);
    void setReduceAnimations (bool);
    void setUiSounds (bool);

    // Favoris (cœur sur la carte) et dernière version vue (« Quoi de neuf »).
    bool isFavourite (const juce::String& path) const              { return settings.favourites.contains (path); }
    void setFavourite (const juce::String& path, bool);
    void setLastSeenVersion (const juce::String&);

    // 3.3.1 : présélection de la carte, zoom de la fenêtre par défaut.
    bool isShortlisted (const juce::String& path) const            { return settings.shortlist.contains (path); }
    void setShortlisted (const juce::String& path, bool);
    void clearShortlist();
    void setDefaultZoom (float);

    // 3.3.1 : catégories renommées, recolorées, créées (8 places) ou supprimées (leurs sons
    // repassent en « Non classé »).
    void setCategoryName (int category, const juce::String& name);
    void setCategoryColour (int category, juce::uint32 argb);       // 0 = couleur d'origine
    int createCategory (const juce::String& name);                  // -1 si les 8 places sont prises
    void deleteCategory (int category);

    // Décisions sur les groupes (rien n'est copié ni supprimé à ce stade)
    enum class Status { toCheck, keepOne, keepAll };
    Status statusOf (const dko::DuplicateGroup&) const;
    juce::String keptPath (const dko::DuplicateGroup&) const;   // le choisi, sinon le conseillé
    void keep (const dko::DuplicateGroup&, const juce::String& path);
    void keepAll (const dko::DuplicateGroup&);
    void resetDecision (const dko::DuplicateGroup&);
    int countToCheck() const;

    // Tri : catégorie de chaque son (choix manuel, sinon suggestion) et genre de chaque kit.
    // Les indices sont ceux de getResults()->sounds.
    int categoryOf (int sound) const;
    bool isSure (int sound) const;                                 // faux : « à vérifier »
    dko::Suggestion::Source sourceOf (int sound) const;
    bool isInLibrary (int sound) const;                            // l'exemplaire gardé (pas un doublon écarté)
    juce::String kitOf (int sound) const;                          // dossier du kit (premier niveau sous le dossier suivi)
    juce::String genreOfKit (const juce::String& kit) const;
    bool isGenreManual (const juce::String& kit) const;
    int countUnsureInLibrary() const;
    void setCategory (const std::vector<int>& sounds, int category);   // aussi « valider » une suggestion
    void setKitGenre (const juce::String& kit, const juce::String& genre);
    juce::StringArray genreNames() const                          { return classifier.genreNames(); }
    juce::File keywordsFile (bool genres) const;
    void reloadKeywords();

    // Bibliothèque propre et Journal
    std::function<void()> onCreateLibraryRequested;                // ouvre la fenêtre de création
    void requestCreateLibrary()                                    { if (onCreateLibraryRequested) onCreateLibraryRequested(); }
    dko::LibraryPlan planLibrary (const juce::File& output) const;
    void setOutputFolder (const juce::File&);
    bool startLibrary (const juce::File& output);
    void stopLibrary()                                             { buildStop.store (true); }
    bool isBuilding() const                                        { return building.load(); }
    const dko::LibraryBuilder::Progress& getBuildProgress() const  { return buildProgress; }
    const dko::JournalEntry* lastBuild() const                     { return lastBuildId.isEmpty() ? nullptr : findEntry (lastBuildId); }
    const std::vector<dko::JournalEntry>& getJournal() const      { return journal; }
    bool undo (const juce::String& entryId, juce::String& error);

    // Carte des sons (v2) : calculée en arrière-plan à la première visite, puis après chaque scan.
    std::shared_ptr<const MapData> getMap() const;                 // nul tant qu'elle n'est pas prête
    void requestMap();
    bool isMapping() const                                         { return mapping.load(); }
    float getMapProgress() const                                   { return mapProgress.load(); }

    // Les k sons les plus ressemblants (copies exactes du son exclues). onlyLibrary : seulement
    // les sons gardés pour la bibliothèque propre.
    std::vector<dko::SoundMap::Neighbour> similarTo (int sound, int k, bool onlyLibrary) const;

    // « Voir sur la carte » depuis une autre page.
    std::function<void (int)> onShowOnMapRequested;
    void showOnMap (int sound)                                     { if (onShowOnMapRequested) onShowOnMapRequested (sound); }

    // Écoute et formes d'onde
    using ClipCallback = std::function<void (std::shared_ptr<const AudioClip>)>;
    void loadClip (const juce::String& path, ClipCallback);
    void play (const std::shared_ptr<const AudioClip>&, double startSeconds, int id);
    void stop();
    PreviewPlayer& getPlayer()                                    { return player; }

private:
    void saveSettings();
    void startJob (dko::Scanner::Job);
    void updateSort();          // après un scan ou un changement de mots-clés
    void updateSelection();     // après une décision dans Doublons
    juce::String rootOf (const juce::String& path) const;
    const dko::JournalEntry* findEntry (const juce::String& id) const;

    PreviewPlayer& player;
    juce::File dataFolder;
    dko::Settings settings;
    dko::Scanner scanner;
    std::shared_ptr<const dko::ScanResults> results;
    dko::ChangeReport changes;

    dko::Classifier classifier;
    std::vector<dko::Suggestion> suggestions;
    std::vector<juce::String> kits;
    std::map<juce::String, juce::String> suggestedGenres;     // kit → genre suggéré
    std::vector<bool> selected;

    std::vector<dko::JournalEntry> journal;
    juce::String lastBuildId;
    std::atomic<bool> building { false }, buildStop { false };
    dko::LibraryBuilder::Progress buildProgress;
    juce::ThreadPool builder { juce::ThreadPoolOptions{}.withThreadName ("Twinless copie").withNumberOfThreads (1) };

    std::shared_ptr<const MapData> map;
    std::shared_ptr<const dko::ScanResults> mapRequestedFor;
    std::atomic<bool> mapping { false }, mapStop { false };
    std::atomic<float> mapProgress { 0.0f };
    juce::ThreadPool mapper { juce::ThreadPoolOptions{}.withThreadName ("Twinless carte").withNumberOfThreads (1) };

    juce::ThreadPool clipLoader { juce::ThreadPoolOptions{}.withThreadName ("Twinless audio").withNumberOfThreads (1) };
    std::map<juce::String, std::shared_ptr<const AudioClip>> clips;
    juce::AudioFormatManager formats;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AppState)
};
