#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>
#include <memory>

// Lecteur de préécoute : joue un sample sur la sortie du plugin (la piste Ableton).
// play() et stop() sont appelés par la fenêtre ; render() par le fil audio.
class PreviewPlayer
{
public:
    void prepare (double hostSampleRate);
    double getHostSampleRate() const      { return hostRate.load(); }

    // buffer est à la fréquence du fichier ; il est converti à celle d'Ableton ici.
    void play (const juce::AudioBuffer<float>& buffer, double bufferRate, double startSeconds, int id);
    void stop();

    // Petit « tic » d'interface (survol d'un point de la carte), mixé par-dessus le son en cours.
    // pitch : 0 à 1, fait varier légèrement la hauteur selon le point.
    void tick (float pitch);

    void render (juce::AudioBuffer<float>& output, int startSample, int numSamples) noexcept;

    bool isPlaying() const                { return playing.load(); }
    int getPlayingId() const              { return playingId.load(); }
    double getPositionSeconds() const;    // position dans le son en cours

private:
    struct Voice
    {
        juce::AudioBuffer<float> data;    // déjà à la fréquence d'Ableton
        double rate = 44100.0;
    };

    std::atomic<double> hostRate { 44100.0 };
    juce::SpinLock lock;
    std::shared_ptr<Voice> voice;
    std::atomic<juce::int64> position { 0 };
    std::atomic<bool> playing { false };
    std::atomic<int> playingId { -1 };

    std::shared_ptr<juce::AudioBuffer<float>> tickSound;   // même règle de partage que voice
    std::atomic<juce::int64> tickPosition { -1 };
};
