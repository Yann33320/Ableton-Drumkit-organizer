#pragma once

#include <juce_core/juce_core.h>

// Petits calculs sur un son, sans interface : utilisés par la fenêtre « Édition du son »
// (accordeur, Snap, silence du début) et testés automatiquement.
namespace dko::sampletools
{
    // Hauteur fondamentale (Hz) d'un extrait mono, méthode YIN simplifiée entre 30 Hz et 2 kHz.
    // Renvoie 0 si le son n'a pas de hauteur nette (bruit, clap…).
    double detectPitch (const float* data, int numSamples, double sampleRate);

    // Passage à zéro le plus proche de « position » (à « radius » échantillons près).
    int nearestZeroCrossing (const float* data, int numSamples, int position, int radius = 2000);

    // Premier échantillon au-dessus du seuil (début réel du son), 0 si tout est au-dessus.
    int firstSoundSample (const float* data, int numSamples, float threshold = 0.01f);

    // Nom d'une note MIDI : 69 → « La 4 (A4) ».
    juce::String noteName (int midiNote);

    // Écart en centièmes de demi-ton entre une fréquence et la note la plus proche ;
    // renvoie la note MIDI la plus proche dans « note ».
    double centsFromNearest (double frequency, double reference, int& note);
}
