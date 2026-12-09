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
    // 3.3.1 : 8 places pour des catégories créées par l'utilisateur (log drum, one shots…),
    // après « Non classé ». Toutes les catégories peuvent être renommées et recolorées.
    enum Id { kick, snare, clap, closedHat, openHat, cymbal, tom, perc, bass808, fx, vocal, unsorted,
              firstCustom, count = firstCustom + 8 };

    juce::String name (int id);           // nom affiché (renommé par l'utilisateur, sinon par défaut)
    juce::String defaultName (int id);    // nom d'origine (vide pour une place perso libre)
    juce::String key (int id);            // nom stable, enregistré dans les réglages (ne change pas au renommage)
    int fromName (const juce::String&);   // nom affiché, nom d'origine ou clé ; -1 si inconnu
    bool isUsed (int id);                 // catégorie d'origine, ou place perso créée
    juce::uint32 colourOverride (int id); // 0 = couleur d'origine

    // Réglages de l'utilisateur : noms (vide = d'origine) et couleurs (0 = d'origine), par id.
    void setCustomisation (const juce::StringArray& names, const juce::Array<juce::int64>& colours);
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
