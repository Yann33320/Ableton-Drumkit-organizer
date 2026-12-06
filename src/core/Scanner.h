#pragma once

#include "DuplicateFinder.h"
#include "Library.h"
#include <juce_events/juce_events.h>
#include <atomic>
#include <memory>
#include <set>

namespace dko
{
// Résultat d'un scan : tous les sons trouvés et les groupes de doublons.
struct ScanResults
{
    std::vector<SoundInfo> sounds;     // triés par chemin
    std::vector<DuplicateGroup> groups;
    int added = 0, updated = 0, removed = 0, unreadable = 0;
    juce::StringArray missingFolders;  // dossiers introuvables (disque débranché…)
    juce::int64 finishedAt = 0;
    bool fromCache = false;            // vrai : résultats du dernier scan, rien n'a été relu
};

// Ce qui a changé sur le disque depuis le dernier scan (vérification rapide, sans analyse).
struct ChangeReport
{
    int added = 0, modified = 0, removed = 0;
    juce::StringArray missingFolders;
    juce::StringArray changedFolders;  // dossiers suivis qui contiennent au moins un changement
    bool any() const { return added + modified + removed > 0; }
};

// Le travail lui-même, sans fil d'exécution : utilisable directement par les tests.
class ScanEngine
{
public:
    ScanEngine();

    struct Progress
    {
        std::atomic<int> phase { 0 };   // 0 rien, 1 liste des fichiers, 2 analyse, 3 recherche des doublons
        std::atomic<int> done { 0 }, total { 0 };
    };

    void setCache (const std::vector<SoundInfo>&);
    std::vector<SoundInfo> getCache() const;
    void clearCache()                                   { cache.clear(); }

    // Relit les dossiers : seuls les fichiers nouveaux ou modifiés sont analysés.
    std::shared_ptr<ScanResults> scan (const juce::StringArray& folders, float threshold,
                                       const std::function<bool()>& shouldStop, Progress* = nullptr);

    // Refait les groupes à partir du cache (après un changement de seuil), sans lire le disque.
    std::shared_ptr<ScanResults> fromCache (const juce::StringArray& folders, float threshold,
                                            const std::function<bool()>& shouldStop);

    // Compare tailles et dates au cache, sans rien analyser.
    ChangeReport checkChanges (const juce::StringArray& folders, const std::function<bool()>& shouldStop) const;

    static bool isInside (const juce::String& path, const juce::StringArray& folders);

private:
    struct Entry { juce::File file; juce::int64 size, modTime; };
    static std::vector<Entry> listFiles (const juce::StringArray& folders, juce::StringArray& missing,
                                         const std::function<bool()>& shouldStop);

    juce::AudioFormatManager formats;
    std::map<juce::String, SoundInfo> cache;
};

// Fait tourner ScanEngine en arrière-plan, pour ne jamais bloquer Ableton ni la fenêtre.
// Les résultats arrivent sur le fil de l'interface.
class Scanner final : private juce::Thread
{
public:
    enum class Job { none, open, refresh, fullScan, regroup };

    explicit Scanner (juce::File dataFolder);
    ~Scanner() override;

    void start (Job, const juce::StringArray& folders, float threshold);
    bool isBusy() const                                  { return busy.load(); }
    const ScanEngine::Progress& getProgress() const      { return progress; }

    std::function<void (std::shared_ptr<const ScanResults>)> onResults;
    std::function<void (const ChangeReport&)> onChanges;

private:
    void run() override;
    void runJob (Job, const juce::StringArray&, float);

    juce::File dataFolder;
    ScanEngine engine;
    ScanEngine::Progress progress;
    bool cacheLoaded = false;
    std::atomic<bool> busy { false };

    juce::CriticalSection lock;
    Job pendingJob = Job::none;
    juce::StringArray pendingFolders;
    float pendingThreshold = 90.0f;
    juce::WaitableEvent wake;

    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Scanner)
};
} // namespace dko
