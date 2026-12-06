#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <vector>

// Résumé d'un fichier audio : ce qu'on affiche (format, durée…) et les deux
// empreintes qui servent à trouver les doublons. Tout le reste du programme
// compare ces résumés, jamais les fichiers eux-mêmes.
namespace dko
{
namespace Fingerprint
{
    constexpr double analysisRate   = 22050.0;  // fréquence commune des empreintes
    constexpr int    frameSize      = 1024;     // une tranche = 46 ms à 22 050 Hz
    constexpr int    numBands       = 16;       // bandes de fréquence par tranche
    constexpr int    valuesPerFrame = numBands + 1;   // + le volume de la tranche
    constexpr int    maxFrames      = 43;       // 2 secondes analysées
    constexpr double maxSecondsRead = 120.0;    // au-delà, le fichier est lu en partie seulement
}

struct SoundInfo
{
    juce::String path;
    juce::int64 fileSize = 0;
    juce::int64 modTime = 0;           // millisecondes depuis 1970
    juce::String format;               // "WAV", "AIFF", "FLAC", "MP3", "OGG"
    double sampleRate = 0.0;
    double duration = 0.0;             // durée du fichier, en secondes
    double activeDuration = 0.0;       // durée sans les silences de début et de fin
    int bitDepth = 0;
    int channels = 0;
    float peakDb = -100.0f;
    juce::uint64 exactHash = 0;        // 0 = fichier silencieux ou illisible
    std::vector<juce::uint8> fingerprint;   // tranches × valuesPerFrame valeurs
    bool readable = false;

    juce::File getFile() const          { return juce::File (path); }
    juce::String getName() const        { return getFile().getFileNameWithoutExtension(); }
    int numFrames() const               { return (int) fingerprint.size() / Fingerprint::valuesPerFrame; }
};

namespace Fingerprint
{
    // Lit le fichier et remplit info (taille et date comprises). Faux si illisible.
    bool analyseFile (juce::AudioFormatManager&, const juce::File&, SoundInfo& info);

    // Calcule les empreintes à partir d'un son mono déjà décodé.
    void analyseSamples (const float* mono, int numSamples, double sampleRate, SoundInfo& info);

    // Ressemblance de deux sons, de 0 à 100 %. Le calcul s'arrête tôt (et renvoie 0)
    // dès qu'il est sûr que le score sera sous stopBelow.
    float similarity (const SoundInfo& a, const SoundInfo& b, float stopBelow = 0.0f);

    // Formats sans perte (WAV, AIFF, FLAC) : préférés quand on choisit le son à garder.
    bool isLossless (const juce::String& format);

    juce::String formatFromFile (const juce::File&);
    bool isAudioFile (const juce::File&);
}
} // namespace dko
