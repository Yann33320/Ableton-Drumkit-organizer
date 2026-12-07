#pragma once

#include "Widgets.h"
#include "../KitModel.h"
#include "../core/DrumSynth.h"

class AppState;

// Fenêtre « Muter » (Twinless 3.1.1), inspirée du principe graine / mutations, sans IA :
// - au centre la graine (le son actuel de la piste, refait avec le synthé de batterie),
//   autour 6 variantes créées par le plugin ; un clic = on écoute (en boucle si la lecture tourne) ;
// - Intensité 1..10 : même intensité = même différence entendue, quel que soit l'instrument ;
// - Garder : la variante devient le son de la piste (Ctrl/Cmd+Z pour revenir) ;
//   Muter encore : la variante choisie devient la nouvelle graine ;
// - historique des générations (retour à n'importe quelle graine) ;
// - réglages de l'ADN modifiables à la main (valeur de la graine marquée, double-clic = retour),
//   cadenas réglage par réglage et par groupe, gardés d'une génération à l'autre ;
// - mode « Kit entier » : 4 variantes du kit complet, chaque piste dans sa famille.
// Les sons créés sont enregistrés dans le dossier de Twinless (« Sons créés ») ; les sons
// d'origine ne sont jamais modifiés.
class MutationWindow final : public juce::Component,
                             private juce::Timer
{
public:
    MutationWindow (KitModel&, SequencerEngine&, int track);
    ~MutationWindow() override;

    std::function<void()> onClose;
    void showWholeKit()                       { setKitMode (true); }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    using Dna = dko::synth::Dna;

    struct Variant
    {
        Dna dna;
        juce::File file;
    };

    struct KitVariant
    {
        std::vector<Dna> dna;                 // une par piste (même ordre), vide si la piste n'a pas de son
        std::vector<juce::File> files;
    };

    void timerCallback() override;
    void close (bool keep);
    void setKitMode (bool);
    void startGeneration();                   // mesure (si besoin) puis variantes, en arrière-plan
    void select (int variant);                // -1 = graine
    void audition (const juce::File&, const Dna*);
    void auditionKit (int variant);
    void restoreOriginal();
    void syncSliders();
    void editParam (int param, float norm);
    void goToGeneration (int index);
    juce::File tempFile();
    static juce::File createdFolder();

    juce::Rectangle<int> card() const;
    juce::Rectangle<float> diagramArea() const;
    juce::Point<float> variantCentre (int index) const;   // -1 = graine
    int variantAt (juce::Point<float>) const;
    juce::Rectangle<float> historyDot (int index) const;

    KitModel& kit;
    SequencerEngine& engine;
    int index;
    dko::Kit original;                        // le kit à l'ouverture (rétabli si on ferme sans garder)
    bool kitMode = false;
    bool startedPlayback = false;

    // Piste.
    dko::synth::Family family = dko::synth::Family::perc;
    std::vector<Dna> history;                 // graines successives
    int historyPos = -1;
    std::vector<Variant> variants;
    int selected = -1, hovered = -2;
    juce::File seedFile;                      // la graine (générations suivantes), rendue
    std::array<bool, dko::synth::numParams> locked {};
    juce::uint32 generation = 1;

    // Kit entier.
    std::vector<Dna> kitSeeds;
    std::vector<KitVariant> kitVariants;
    std::vector<std::vector<Dna>> kitHistory;

    // Travail en arrière-plan.
    juce::ThreadPool worker { juce::ThreadPoolOptions{}.withThreadName ("Twinless mutation").withNumberOfThreads (1) };
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
    std::atomic<int> job { 0 };
    juce::String status;
    bool busy = false;

    // Écoute : on attend que le son soit chargé avant de le jouer.
    juce::String pendingPath;
    int pendingTicks = 0;
    double renderDue = 0.0;                   // réglage de l'ADN modifié : rendu différé

    juce::TextButton trackMode { "Cette piste" }, wholeKit { "Kit entier" };
    juce::TextButton again { "Muter encore" }, keep { "Garder" }, cancel { "Annuler" };
    juce::Slider intensity;
    widgets::IconButton closeButton { 22 };

    struct ParamRow
    {
        int param;
        juce::Slider slider;
        juce::Rectangle<int> lockBox;
    };
    juce::OwnedArray<ParamRow> rows;
    std::array<juce::TextButton, 4> groupLocks;
    bool syncing = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MutationWindow)
};
