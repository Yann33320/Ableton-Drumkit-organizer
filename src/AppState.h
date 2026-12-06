#pragma once

#include <juce_events/juce_events.h>
#include "core/Scanner.h"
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

    // Décisions sur les groupes (rien n'est copié ni supprimé à ce stade)
    enum class Status { toCheck, keepOne, keepAll };
    Status statusOf (const dko::DuplicateGroup&) const;
    juce::String keptPath (const dko::DuplicateGroup&) const;   // le choisi, sinon le conseillé
    void keep (const dko::DuplicateGroup&, const juce::String& path);
    void keepAll (const dko::DuplicateGroup&);
    void resetDecision (const dko::DuplicateGroup&);
    int countToCheck() const;

    // Écoute et formes d'onde
    using ClipCallback = std::function<void (std::shared_ptr<const AudioClip>)>;
    void loadClip (const juce::String& path, ClipCallback);
    void play (const std::shared_ptr<const AudioClip>&, double startSeconds, int id);
    void stop();
    PreviewPlayer& getPlayer()                                    { return player; }

private:
    void saveSettings();
    void startJob (dko::Scanner::Job);

    PreviewPlayer& player;
    juce::File dataFolder;
    dko::Settings settings;
    dko::Scanner scanner;
    std::shared_ptr<const dko::ScanResults> results;
    dko::ChangeReport changes;

    juce::ThreadPool clipLoader { juce::ThreadPoolOptions{}.withThreadName ("Drumkit Organizer audio").withNumberOfThreads (1) };
    std::map<juce::String, std::shared_ptr<const AudioClip>> clips;
    juce::AudioFormatManager formats;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AppState)
};
