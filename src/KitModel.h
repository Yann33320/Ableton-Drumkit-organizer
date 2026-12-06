#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include "SequencerEngine.h"

// Le kit tel que l'interface le voit et le modifie (fil de l'interface uniquement).
// Chaque modification garde l'état précédent pour Ctrl/Cmd+Z, puis envoie une copie
// au moteur audio. Charge aussi les sons des pistes en arrière-plan.
class KitModel final : public juce::ChangeBroadcaster
{
public:
    explicit KitModel (SequencerEngine&);
    ~KitModel() override;

    const dko::Kit& get() const                       { return kit; }

    // Modification annulable en une fois (clic, ajout, suppression…).
    void edit (const std::function<void (dko::Kit&)>&);

    // Geste continu (bouton tourné, case glissée) : un seul point d'annulation au début,
    // puis des modifications sans nouvel enregistrement.
    void beginGesture();
    void editQuiet (const std::function<void (dko::Kit&)>&);

    void replace (const dko::Kit&, bool undoable);     // chargement d'un kit, d'un projet
    bool undo();
    bool redo();
    bool canUndo() const                              { return ! undoStack.empty(); }
    bool canRedo() const                              { return ! redoStack.empty(); }

    // Piste choisie dans la colonne (n'est pas annulable, n'est pas un réglage du kit).
    int getSelectedTrack() const                      { return selectedTrack; }
    void selectTrack (int);

    // Son chargé d'une piste (nul tant qu'il n'est pas prêt) : vignettes de forme d'onde.
    std::shared_ptr<const SampleData> sampleOf (const juce::String& path) const;

    // Fichier du dernier kit enregistré ou chargé (.twinless).
    juce::File kitFile;

private:
    void publish();
    void requestSample (const juce::String& path);

    SequencerEngine& engine;
    dko::Kit kit;
    std::vector<dko::Kit> undoStack, redoStack;
    int selectedTrack = 0;

    std::map<juce::String, std::shared_ptr<const SampleData>> samples;
    std::set<juce::String> loading, failed;
    juce::AudioFormatManager formats;
    juce::ThreadPool loader { juce::ThreadPoolOptions{}.withThreadName ("Twinless sons").withNumberOfThreads (1) };
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KitModel)
};
