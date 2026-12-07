#include "TrackFilter.h"
#include "Kit.h"

namespace dko
{
namespace
{
    constexpr float switchSeconds = 0.005f;      // micro-fondu d'un changement de mode ou de circuit
    constexpr float smoothSeconds = 0.006f;      // glissement de la fréquence, du drive, de la résonance

    // Drive maximal (gain d'entrée) de chaque circuit : chacun a sa propre courbe de saturation.
    constexpr float maxDrive[numFilterTypes] = { 8.0f, 10.0f, 12.0f, 10.0f, 14.0f };

    inline float softClip (float x, float limit) noexcept   { return limit * std::tanh (x / limit); }
}

float TrackFilter::cutoffOf (float amount) noexcept
{
    const auto a = std::abs (amount);
    return amount < 0.0f ? 20000.0f * std::pow (100.0f / 20000.0f, a)
                         : 20.0f * std::pow (8000.0f / 20.0f, a);
}

void TrackFilter::prepare (double sampleRate, int block)
{
    rate = sampleRate > 0.0 ? sampleRate : 44100.0;
    maxBlock = juce::jmax (1, block);
    oversampler.initProcessing ((size_t) maxBlock);
    dryL.allocate ((size_t) maxBlock, true);
    dryR.allocate ((size_t) maxBlock, true);
    wetStep = 1.0f / (switchSeconds * (float) rate);
    reset();
}

void TrackFilter::reset()
{
    oversampler.reset();
    clearStates();
    current = wanted = {};
    wet = 0.0f;
    first = true;
}

void TrackFilter::clearStates() noexcept
{
    for (auto& c : ch)
        c = {};
    coeffCounter = 0;
}

float TrackFilter::runSample (Channel& c, float x) noexcept
{
    const auto type = current.type;

    // Drive avant le filtre, volume compensé (un son moyen garde le même niveau).
    if (drive > 0.0005f)
    {
        const auto dg = 1.0f + drive * drive * maxDrive[type];
        x = std::tanh (dg * x) * (0.35f / std::tanh (0.35f * dg));
    }

    if (current.mode == 0)
        return x;

    const auto lowpass = current.mode < 0;
    float y = 0.0f;

    if (type == filterSvf || type == filterMs2 || type == filterDfm)
    {
        // Filtre à variable d'état (forme « TPT », stable même quand les réglages bougent).
        const auto k = type == filterSvf ? 2.0f - 1.94f * resonance
                     : type == filterMs2 ? 2.0f - 1.98f * resonance
                                         : 2.0f - 1.85f * resonance;
        auto in = x;
        if (type == filterDfm)
            in += 0.45f * resonance * std::tanh (1.5f * c.last);      // sa propre distorsion réinjectée

        const auto hp = (in - (k + g) * c.s1 - c.s2) / (1.0f + g * (g + k));
        const auto bp = g * hp + c.s1;
        const auto lp = g * bp + c.s2;
        c.s1 = g * hp + bp;
        c.s2 = g * bp + lp;

        if (type == filterMs2)
            c.s1 = softClip (c.s1, 0.8f);                             // résonance écrêtée en douceur
        else if (type == filterDfm)
        {
            c.s1 = softClip (c.s1, 1.2f);
            c.s2 = softClip (c.s2, 1.5f);
        }
        y = lowpass ? lp : hp;
    }
    else
    {
        // Échelle (ladder) : 4 étages (PRD) ou 3 étages à diodes, réinjection saturée.
        const auto stages = type == filterPrd ? 4 : 3;
        const auto k = resonance * (type == filterPrd ? 4.2f : 8.6f);
        const auto G = g / (1.0f + g);
        const auto keep = keepLow ? 1.0f : 0.0f;                       // garder le grave (et le niveau)

        auto in = std::tanh (x - k * (c.last - keep * x));
        for (int s = 0; s < stages; ++s)
        {
            if (type == filterDiode && s > 0)
                in = std::tanh (1.25f * in) * 0.8f + 0.03f * in * in;  // diodes : plus sale, asymétrique
            const auto v = G * (in - c.st[s]);
            const auto lp = v + c.st[s];
            c.st[s] = lp + v;
            in = lowpass ? lp : in - lp;
        }
        y = in;
    }

    c.last = y;
    return y;
}

void TrackFilter::process (float* left, float* right, int n, const Settings& s) noexcept
{
    const auto mode = s.amount < -0.02f ? -1 : (s.amount > 0.02f ? 1 : 0);
    wanted.active = mode != 0 || s.drive > 0.001f;
    wanted.mode = mode;
    wanted.type = juce::jlimit (0, numFilterTypes - 1, s.type);

    if (! current.active && wet <= 0.0f && ! wanted.active)
    {
        first = true;
        return;                                  // tout est neutre : rien à calculer
    }

    if (wanted != current && wet <= 0.0f)
    {
        current = wanted;
        clearStates();
        oversampler.reset();
    }

    const auto fs2 = (float) rate * 2.0f;
    const auto targetCutoff = juce::jlimit (20.0f, (float) rate * 0.45f, cutoffOf (s.amount));
    if (first)
    {
        cutoff = targetCutoff;
        drive = s.drive;
        resonance = s.resonance;
        g = std::tan (juce::MathConstants<float>::pi * cutoff / fs2);
        first = false;
    }
    keepLow = s.keepLow;

    n = juce::jmin (n, maxBlock);
    std::copy (left, left + n, dryL.get());
    std::copy (right, right + n, dryR.get());

    if (current.active)
    {
        float* chans[] = { left, right };
        juce::dsp::AudioBlock<float> block (chans, 2, (size_t) n);
        auto up = oversampler.processSamplesUp (block);
        auto* a = up.getChannelPointer (0);
        auto* b = up.getChannelPointer (1);
        const auto smooth = 1.0f - std::exp (-8.0f / (smoothSeconds * fs2));   // par lot de 8 échantillons

        for (size_t i = 0; i < up.getNumSamples(); ++i)
        {
            if ((coeffCounter++ & 7) == 0)
            {
                cutoff *= std::pow (targetCutoff / cutoff, smooth);
                drive += (s.drive - drive) * smooth;
                resonance += (s.resonance - resonance) * smooth;
                g = std::tan (juce::MathConstants<float>::pi * juce::jmin (cutoff, fs2 * 0.24f) / fs2);
            }
            a[i] = runSample (ch[0], a[i]);
            b[i] = runSample (ch[1], b[i]);
        }
        oversampler.processSamplesDown (block);
    }

    // Mélange avec le son d'origine : le filtre entre et sort en micro-fondu.
    const auto target = (wanted == current && current.active) ? 1.0f : 0.0f;
    for (int i = 0; i < n; ++i)
    {
        wet = target > wet ? juce::jmin (target, wet + wetStep) : juce::jmax (target, wet - wetStep);
        if (! current.active)
        {
            left[i] = dryL[i];
            right[i] = dryR[i];
        }
        else if (wet < 1.0f)
        {
            left[i] = dryL[i] + wet * (left[i] - dryL[i]);
            right[i] = dryR[i] + wet * (right[i] - dryR[i]);
        }
    }

    if (wet <= 0.0f && wanted != current)
    {
        current = wanted;                        // prochain bloc : le nouveau circuit entre en fondu
        clearStates();
        oversampler.reset();
    }
}
} // namespace dko
