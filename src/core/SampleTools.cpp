#include "SampleTools.h"

namespace dko::sampletools
{
double detectPitch (const float* x, int n, double rate)
{
    if (x == nullptr || n < 256 || rate <= 0.0)
        return 0.0;

    const auto minLag = juce::jmax (2, (int) (rate / 2000.0));
    const auto maxLag = juce::jmin (n / 2, (int) (rate / 30.0));
    const auto w = juce::jmin (n - maxLag, 4096);
    if (maxLag <= minLag || w < 128)
        return 0.0;

    // Fonction de différence cumulée normalisée (YIN).
    std::vector<double> d ((size_t) maxLag + 1, 0.0);
    double running = 0.0;
    d[0] = 1.0;
    for (int tau = 1; tau <= maxLag; ++tau)
    {
        double sum = 0.0;
        for (int i = 0; i < w; ++i)
        {
            const auto diff = (double) x[i] - (double) x[i + tau];
            sum += diff * diff;
        }
        running += sum;
        d[(size_t) tau] = running > 0.0 ? sum * tau / running : 1.0;
    }

    int best = -1;
    for (int tau = minLag; tau < maxLag; ++tau)
        if (d[(size_t) tau] < 0.15)
        {
            while (tau + 1 < maxLag && d[(size_t) tau + 1] < d[(size_t) tau])
                ++tau;
            best = tau;
            break;
        }

    if (best < 0)
        return 0.0;

    // Interpolation parabolique autour du minimum.
    const auto a = d[(size_t) best - 1], b = d[(size_t) best], c = d[(size_t) best + 1];
    const auto den = a - 2.0 * b + c;
    const auto shift = std::abs (den) > 1.0e-12 ? 0.5 * (a - c) / den : 0.0;
    return rate / ((double) best + juce::jlimit (-1.0, 1.0, shift));
}

int nearestZeroCrossing (const float* x, int n, int pos, int radius)
{
    if (x == nullptr || n < 2)
        return 0;
    pos = juce::jlimit (0, n - 1, pos);
    for (int r = 0; r <= radius; ++r)
        for (int sgn : { -1, 1 })
        {
            const auto i = pos + sgn * r;
            if (i >= 1 && i < n && ((x[i - 1] <= 0.0f && x[i] >= 0.0f) || (x[i - 1] >= 0.0f && x[i] <= 0.0f)))
                return i;
        }
    return pos;
}

int firstSoundSample (const float* x, int n, float threshold)
{
    for (int i = 0; i < n; ++i)
        if (std::abs (x[i]) >= threshold)
            return i;
    return 0;
}

juce::String noteName (int midi)
{
    static const char* fr[] = { "Do", "Do#", u8"Ré", u8"Ré#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si" };
    static const char* en[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const auto n = ((midi % 12) + 12) % 12;
    const auto octave = midi / 12 - 1;
    return juce::String::fromUTF8 (fr[n]) + " " + juce::String (octave) + "  (" + en[n] + juce::String (octave) + ")";
}

double centsFromNearest (double f, double ref, int& note)
{
    if (f <= 0.0 || ref <= 0.0)
    {
        note = -1;
        return 0.0;
    }
    const auto exact = 69.0 + 12.0 * std::log2 (f / ref);
    note = (int) std::round (exact);
    return (exact - note) * 100.0;
}
}
