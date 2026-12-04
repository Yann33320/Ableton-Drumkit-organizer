#pragma once

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>

// Vérifie sur GitHub si une nouvelle version du plugin est publiée (Releases),
// puis télécharge le zip adapté (Mac ou Windows) dans le dossier Téléchargements.
// Le travail réseau se fait en arrière-plan ; les résultats arrivent sur le fil
// de l'interface via onStatusChanged. Rien n'est installé automatiquement.
class UpdateChecker final : private juce::Thread
{
public:
    enum class State { idle, checking, upToDate, available, downloading, downloaded, failed };

    struct Status
    {
        State state = State::idle;
        juce::String latestVersion;   // ex. "0.2.0"
        juce::String message;         // texte prêt à afficher
        juce::File downloadedFile;
    };

    UpdateChecker();
    ~UpdateChecker() override;

    void checkForUpdate();
    void downloadUpdate();             // uniquement après un état « available »

    std::function<void (const Status&)> onStatusChanged;

    // Compare deux versions « 1.2.3 » (le préfixe « v » est ignoré).
    // Renvoie vrai si candidate est plus récente que current.
    static bool isNewer (const juce::String& candidate, const juce::String& current);

private:
    void run() override;
    void doCheck();
    void doDownload();
    void publish (Status);

    enum class Job { none, check, download };
    std::atomic<Job> job { Job::none };

    juce::String assetUrl, assetName;  // lus par le fil d'arrière-plan uniquement entre deux tâches
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UpdateChecker)
};
