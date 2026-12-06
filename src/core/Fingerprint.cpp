#include "Fingerprint.h"
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cmath>

namespace dko::Fingerprint
{
namespace
{
    constexpr float silenceExact = 2.0f / 32767.0f;   // « silence » pour l'empreinte exacte
    constexpr float silenceNear  = 0.00316f;           // −50 dB sous le pic pour l'empreinte proche
    constexpr float floorDb      = -60.0f;             // en dessous, une bande compte comme vide
    constexpr float stepsPerDb   = 4.0f;               // précision des valeurs stockées : 0,25 dB
    constexpr float scoreRangeDb = 12.0f;              // écart moyen qui donne un score de 0 %

    // Limites des 16 bandes (indices de case FFT), réparties de 40 Hz à 11 kHz.
    const std::array<int, numBands + 1>& bandEdges()
    {
        static const auto edges = []
        {
            std::array<int, numBands + 1> e {};
            const auto binHz = analysisRate / frameSize;

            for (int i = 0; i <= numBands; ++i)
            {
                const auto hz = 40.0 * std::pow ((analysisRate / 2.0) / 40.0, (double) i / numBands);
                e[(size_t) i] = juce::jlimit (1, frameSize / 2, (int) std::lround (hz / binHz));

                if (i > 0 && e[(size_t) i] <= e[(size_t) i - 1])
                    e[(size_t) i] = e[(size_t) i - 1] + 1;
            }

            return e;
        }();

        return edges;
    }

    juce::uint8 quantise (float db)
    {
        return (juce::uint8) juce::jlimit (0, 255, (int) std::lround ((db - floorDb) * stepsPerDb));
    }

    // Empreinte exacte : le son en 16 bits, silences retirés, résumé par un hash 64 bits (FNV-1a).
    juce::uint64 exactHashOf (const float* x, int n)
    {
        int first = -1, last = -1;

        for (int i = 0; i < n; ++i)
            if (std::abs (x[i]) > silenceExact)
            {
                if (first < 0) first = i;
                last = i;
            }

        if (first < 0)
            return 0;

        juce::uint64 h = 14695981039346656037ull;

        for (int i = first; i <= last; ++i)
        {
            const auto q = (juce::int16) juce::jlimit (-32768, 32767, (int) std::lround (x[i] * 32767.0f));
            const auto u = (juce::uint16) q;
            h = (h ^ (u & 0xff)) * 1099511628211ull;
            h = (h ^ (u >> 8))   * 1099511628211ull;
        }

        return h == 0 ? 1 : h;
    }

    // Ramène le son à 22 050 Hz, avec un filtre pour ne pas replier les aigus.
    std::vector<float> resample (const float* x, int n, double rate)
    {
        if (std::abs (rate - analysisRate) < 1.0)
            return { x, x + n };

        std::vector<float> source (x, x + n);

        if (rate > analysisRate)
        {
            for (int pass = 0; pass < 2; ++pass)
            {
                juce::IIRFilter filter;
                filter.setCoefficients (juce::IIRCoefficients::makeLowPass (rate, analysisRate * 0.45));
                filter.processSamples (source.data(), n);
            }
        }

        const auto ratio = rate / analysisRate;
        const auto outCount = (int) std::floor (n / ratio);
        std::vector<float> out ((size_t) juce::jmax (0, outCount));

        juce::LagrangeInterpolator interpolator;
        interpolator.process (ratio, source.data(), out.data(), outCount, n, 0);
        return out;
    }
}

bool isLossless (const juce::String& format)
{
    return format == "WAV" || format == "AIFF" || format == "FLAC";
}

juce::String formatFromFile (const juce::File& f)
{
    const auto ext = f.getFileExtension().toLowerCase();

    if (ext == ".wav" || ext == ".wave")  return "WAV";
    if (ext == ".aif" || ext == ".aiff")  return "AIFF";
    if (ext == ".flac")                   return "FLAC";
    if (ext == ".mp3")                    return "MP3";
    if (ext == ".ogg")                    return "OGG";
    return {};
}

bool isAudioFile (const juce::File& f)
{
    return formatFromFile (f).isNotEmpty() && ! f.getFileName().startsWith (".");
}

void analyseSamples (const float* mono, int n, double rate, SoundInfo& info)
{
    info.exactHash = 0;
    info.fingerprint.clear();
    info.activeDuration = 0.0;
    info.peakDb = -100.0f;

    if (n <= 0 || rate <= 0.0)
        return;

    float peak = 0.0f;
    for (int i = 0; i < n; ++i)
        peak = juce::jmax (peak, std::abs (mono[i]));

    info.peakDb = juce::Decibels::gainToDecibels (peak, -100.0f);
    info.exactHash = exactHashOf (mono, n);

    auto x = resample (mono, n, rate);
    float peak22 = 0.0f;
    for (auto v : x)
        peak22 = juce::jmax (peak22, std::abs (v));

    if (peak22 < 1.0e-6f)
        return;

    // Normalisation au pic : efface les écarts de volume entre deux copies.
    for (auto& v : x)
        v /= peak22;

    int first = -1, last = -1;
    for (int i = 0; i < (int) x.size(); ++i)
        if (std::abs (x[(size_t) i]) > silenceNear)
        {
            if (first < 0) first = i;
            last = i;
        }

    if (first < 0)
        return;

    info.activeDuration = (last - first + 1) / analysisRate;

    juce::dsp::FFT fft (10);   // 2^10 = 1024 points
    jassert (fft.getSize() == frameSize);
    juce::dsp::WindowingFunction<float> window ((size_t) frameSize, juce::dsp::WindowingFunction<float>::hann, false);
    std::vector<float> buffer ((size_t) frameSize * 2);
    const auto& edges = bandEdges();
    const auto fullScale = frameSize / 4.0f;   // amplitude FFT d'un sinus plein volume après fenêtre de Hann

    for (int frame = 0; frame < maxFrames; ++frame)
    {
        const auto start = first + frame * frameSize;
        if (start > last)
            break;

        std::fill (buffer.begin(), buffer.end(), 0.0f);
        double energy = 0.0;

        for (int i = 0; i < frameSize && start + i <= last; ++i)
        {
            buffer[(size_t) i] = x[(size_t) (start + i)];
            energy += (double) buffer[(size_t) i] * buffer[(size_t) i];
        }

        info.fingerprint.push_back (quantise (10.0f * std::log10 ((float) (energy / frameSize) + 1.0e-12f)));

        window.multiplyWithWindowingTable (buffer.data(), (size_t) frameSize);
        fft.performFrequencyOnlyForwardTransform (buffer.data(), true);

        for (int b = 0; b < numBands; ++b)
        {
            double power = 0.0;
            for (int bin = edges[(size_t) b]; bin < edges[(size_t) b + 1]; ++bin)
            {
                const auto m = buffer[(size_t) bin] / fullScale;
                power += (double) m * m;
            }

            power /= (edges[(size_t) b + 1] - edges[(size_t) b]);
            info.fingerprint.push_back (quantise (10.0f * std::log10 ((float) power + 1.0e-12f)));
        }
    }
}

bool analyseFile (juce::AudioFormatManager& formats, const juce::File& file, SoundInfo& info)
{
    info.path = file.getFullPathName();
    info.fileSize = file.getSize();
    info.modTime = file.getLastModificationTime().toMilliseconds();
    info.format = formatFromFile (file);
    info.readable = false;

    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

    if (reader == nullptr || reader->sampleRate <= 0.0 || reader->numChannels == 0)
        return false;

    info.sampleRate = reader->sampleRate;
    info.bitDepth = (int) reader->bitsPerSample;
    info.channels = (int) reader->numChannels;
    info.duration = (double) reader->lengthInSamples / reader->sampleRate;

    const auto toRead = (int) juce::jmin (reader->lengthInSamples, (juce::int64) (maxSecondsRead * reader->sampleRate));

    if (toRead <= 0)
        return false;

    const auto channels = (int) juce::jmin (reader->numChannels, 2u);
    juce::AudioBuffer<float> buffer (channels, toRead);

    if (! reader->read (&buffer, 0, toRead, 0, true, channels > 1))
        return false;

    // Mono : moyenne des deux canaux.
    if (channels > 1)
    {
        buffer.addFrom (0, 0, buffer, 1, 0, toRead);
        buffer.applyGain (0, 0, toRead, 0.5f);
    }

    analyseSamples (buffer.getReadPointer (0), toRead, reader->sampleRate, info);
    info.readable = true;
    return true;
}

float similarity (const SoundInfo& a, const SoundInfo& b, float stopBelow)
{
    const auto fa = a.numFrames(), fb = b.numFrames();

    if (fa == 0 || fb == 0)
        return 0.0f;

    // Écart moyen, en dB, entre les deux empreintes. Une tranche absente d'un côté compte comme du silence.
    const auto frames = juce::jmax (fa, fb);
    const auto total = (double) frames * valuesPerFrame;
    const auto allowed = (1.0 - stopBelow / 100.0) * scoreRangeDb * stepsPerDb * total;
    double sum = 0.0;

    for (int f = 0; f < frames; ++f)
    {
        for (int v = 0; v < valuesPerFrame; ++v)
        {
            const int va = f < fa ? a.fingerprint[(size_t) (f * valuesPerFrame + v)] : 0;
            const int vb = f < fb ? b.fingerprint[(size_t) (f * valuesPerFrame + v)] : 0;
            sum += std::abs (va - vb);
        }

        if (stopBelow > 0.0f && sum > allowed)
            return 0.0f;
    }

    const auto meanDb = sum / total / stepsPerDb;
    return (float) juce::jlimit (0.0, 100.0, 100.0 * (1.0 - meanDb / scoreRangeDb));
}
} // namespace dko::Fingerprint
