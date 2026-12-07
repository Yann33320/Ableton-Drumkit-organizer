#pragma once

#include "Fingerprint.h"

// Tri : suggère la catégorie (Kick, Snare…) et le genre (Trap, House…) de chaque son.
// 1. par le nom du fichier, puis par ses dossiers (listes de mots-clés modifiables) ;
// 2. sinon par le son (basses, brillance, durée), toujours affiché « à vérifier ».
namespace dko
{
namespace Category
{
    // L'ordre est celui des pads de la page Tri ; le nom sert aussi de dossier dans la bibliothèque propre.
    enum Id { kick, snare, clap, closedHat, openHat, cymbal, tom, perc, bass808, fx, vocal, unsorted, count };

    juce::String name (int id);
    int fromName (const juce::String&);   // -1 si inconnu
}

struct Suggestion
{
    enum class Source { name, folder, sound, none, manual };

    int category = Category::unsorted;
    Source source = Source::none;
    bool sure = false;                  // faux : LED ambre « À vérifier »
};

class Classifier
{
public:
    Classifier();   // mots-clés par défaut

    // Fichiers texte modifiables (une ligne par catégorie : « Kick: kick, kik, bd »).
    static juce::String defaultCategoryKeywords();
    static juce::String defaultGenreKeywords();
    void setCategoryKeywords (const juce::String& text);
    void setGenreKeywords (const juce::String& text);

    // Crée les deux fichiers s'ils manquent, puis les lit.
    void loadFrom (const juce::File& dataFolder);

    // root : le dossier suivi qui contient le son (on ne cherche pas au-dessus).
    Suggestion suggest (const SoundInfo&, const juce::String& root = {}) const;
    juce::String suggestGenre (const juce::String& path, const juce::String& root = {}) const;
    juce::StringArray genreNames() const;

    // Boucle (rythme, mélodie qui se répète) ou son seul (one-shot) ? Par le nom et les dossiers
    // (« loop », « boucle », « 120 bpm », « one shot »), sinon par la durée et le nombre d'attaques.
    static bool isLikelyLoop (const SoundInfo&);

    // « Big_KickHard02.wav » → big, kick, hard, 02
    static juce::StringArray tokenise (const juce::String&);

private:
    struct Keywords { juce::String label; std::vector<juce::StringArray> words; };   // chaque mot-clé = suite de mots
    static std::vector<Keywords> parse (const juce::String&);

    // Meilleure correspondance dans un texte : indice, longueur du mot-clé, et ambiguïté.
    struct Match { int index = -1; int length = 0; bool ambiguous = false; };
    static Match bestMatch (const std::vector<Keywords>&, const juce::StringArray& tokens);

    Suggestion bySound (const SoundInfo&) const;

    std::vector<Keywords> categories, genres;
};
} // namespace dko
