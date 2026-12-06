#pragma once

#include "Scanner.h"
#include <array>

// La bibliothèque propre : un NOUVEAU dossier où chaque son existe une seule fois,
// rangé par catégorie. Les dossiers d'origine sont seulement lus ; ce module est le seul
// qui écrit sur le disque, et uniquement dans le dossier de sortie.
namespace dko
{
// Une création de bibliothèque, telle qu'inscrite au Journal.
struct JournalEntry
{
    juce::String id;
    juce::int64 date = 0;
    juce::String output;               // dossier de la bibliothèque
    juce::StringArray files;           // chemins copiés, relatifs au dossier de sortie
    juce::int64 bytes = 0;
    bool interrupted = false;
    bool undone = false;
};

struct LibraryPlan
{
    struct Item { int sound; int category; juce::String destination; };   // destination relative

    std::vector<Item> toCopy;
    int alreadyThere = 0;              // déjà dans la bibliothèque (création précédente)
    int duplicatesLeftOut = 0;         // exemplaires en trop, non copiés
    int unverifiedGroups = 0;          // groupes « à vérifier » : la version conseillée est prise
    int unreadable = 0;
    juce::int64 bytesNeeded = 0;
    juce::int64 bytesFree = -1;
    juce::String problem;              // non vide : la création est impossible (texte pour l'utilisateur)

    std::array<int, 12> perCategory {};
};

namespace LibraryBuilder
{
    constexpr const char* manifestName = ".drumkit-organizer.json";

    // Garde un seul exemplaire de chaque son, selon les décisions prises dans Doublons
    // (clé de groupe → « keep:<chemin> » ou « both »). Un groupe sans décision prend la version
    // conseillée ; un groupe « même nom » sans décision garde tous ses sons (ils sont différents).
    std::vector<bool> selectSounds (const ScanResults&, const std::map<juce::String, juce::String>& decisions,
                                    int* unverifiedGroups = nullptr);

    // Prépare la copie sans rien écrire : destinations, collisions (« _2 »), place disque.
    LibraryPlan plan (const ScanResults&, const std::vector<bool>& selected, const std::vector<int>& categoryOf,
                      const juce::File& output, const juce::StringArray& watchedFolders);

    struct Progress { std::atomic<int> done { 0 }, total { 0 }; };

    // Copie (fichier temporaire puis renommage : jamais de fichier à moitié écrit).
    // Peut être interrompue entre deux fichiers ; ce qui est copié reste inscrit et annulable.
    JournalEntry run (const ScanResults&, const LibraryPlan&, const juce::File& output,
                      const std::function<bool()>& shouldStop = {}, Progress* = nullptr);

    // Annuler : supprime exactement les fichiers copiés par cette création, et les dossiers vidés.
    bool undo (JournalEntry&, juce::String& error);

    std::vector<JournalEntry> loadJournal (const juce::File& dataFolder);
    bool saveJournal (const juce::File& dataFolder, const std::vector<JournalEntry>&);
}
} // namespace dko
