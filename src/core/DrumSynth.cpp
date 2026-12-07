#include "DrumSynth.h"
#include "Classifier.h"
#include "SampleTools.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include <random>

namespace dko::synth
{
namespace
{
    // Plages des réglages (libellés affichés dans la fenêtre « Muter »).
    const std::array<ParamInfo, numParams> params { {
        { "Note",                       30.0f, 2000.0f, true,  groupPitch },
        { "Départ du glissement",        0.0f,    6.0f, false, groupFixed },
        { "Durée du glissement",       0.002f,   0.15f, true,  groupFixed },
        { "Corps",                       0.0f,    1.0f, false, groupLevels },
        { "Chute du corps",            0.01f,     3.0f, true,  groupEnvelope },
        { "Arrêt",                      0.03f,    3.0f, true,  groupEnvelope },
        { "Saturation",                  0.0f,    1.5f, false, groupColour },
        { "Asymétrie",                   0.0f,    0.6f, false, groupColour },
        { "Type de saturation",          0.0f,    2.0f, false, groupColour },
        { "Knock (medium)",              0.0f,    3.0f, false, groupLevels },
        { "Chute du knock",            0.005f,    0.4f, true,  groupEnvelope },
        { "Clic d'attaque",              0.0f,    1.0f, false, groupLevels },
        { "Bruit",                       0.0f,    1.0f, false, groupLevels },
        { "Chute du bruit",            0.005f,    1.5f, true,  groupEnvelope },
        { "Couleur du bruit",          200.0f, 14000.0f, true, groupColour },
        { "Largeur du bruit",           0.05f,    1.0f, false, groupColour },
        { "Salves (clap)",               0.0f,    1.0f, false, groupEnvelope },
    } };

    // Ce qui s'entend vraiment sur chaque famille : poids de chaque réglage dans une mutation.
    // 0 = ce réglage ne mute pas pour cette famille (ex. la note d'une 808 reste verrouillée).
    std::array<float, numParams> weightsOf (Family f)
    {
        //                     note glide gT  body bDec len  drv  asym clip knk  kDec clk  nse  nDec nFrq nWid burst
        switch (f)
        {
            case Family::kick:    return { 0.3f, 0, 0, 0.2f, 1.0f, 0.8f, 1.0f, 0.5f, 0.6f, 0.8f, 0.5f, 1.0f, 0.3f, 0.3f, 0.4f, 0.2f, 0.0f };
            case Family::snare:   return { 0.6f, 0, 0, 0.6f, 0.7f, 0.5f, 0.5f, 0.3f, 0.3f, 0.5f, 0.4f, 0.7f, 1.0f, 1.0f, 1.0f, 0.8f, 0.2f };
            case Family::clap:    return { 0.2f, 0, 0, 0.2f, 0.3f, 0.2f, 0.4f, 0.2f, 0.2f, 0.2f, 0.2f, 0.5f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
            case Family::hat:     return { 0.0f, 0, 0, 0.1f, 0.1f, 0.1f, 0.3f, 0.1f, 0.2f, 0.0f, 0.0f, 0.6f, 1.0f, 1.0f, 1.0f, 1.0f, 0.1f };
            case Family::bass808: return { 0.0f, 0, 0, 0.2f, 1.0f, 1.0f, 1.0f, 0.8f, 1.0f, 1.0f, 0.7f, 0.7f, 0.1f, 0.1f, 0.1f, 0.0f, 0.0f };
            case Family::tom:     return { 0.6f, 0, 0, 0.3f, 1.0f, 0.8f, 0.6f, 0.3f, 0.4f, 0.6f, 0.4f, 0.8f, 0.4f, 0.4f, 0.5f, 0.3f, 0.0f };
            case Family::perc:    break;
        }
        return { 0.6f, 0, 0, 0.5f, 0.8f, 0.6f, 0.6f, 0.4f, 0.5f, 0.6f, 0.5f, 0.6f, 0.8f, 0.8f, 0.8f, 0.6f, 0.3f };
    }

    float clampTo (int p, float x)          { return juce::jlimit (params[(size_t) p].min, params[(size_t) p].max, x); }

    // Petit générateur de bruit reproductible (même graine → même bruit).
    struct Noise
    {
        juce::uint32 s;
        float next()  { s = s * 1664525u + 1013904223u; return (float) (s >> 8) / 8388608.0f - 1.0f; }
    };

    juce::AudioBuffer<float> renderImpl (const Dna& d, juce::uint32 seed, double maxSeconds)
    {
        const auto rate = renderRate;
        const auto bodyOn = d.get (body) > 0.001f;
        auto end = 0.02;
        if (bodyOn)                    end = juce::jmax (end, (double) d.get (length) + 0.045);
        if (d.get (noise) > 0.001f)    end = juce::jmax (end, (double) d.get (noiseDecay) * 6.9 + 0.02 * d.get (bursts));
        if (d.get (knock) > 0.001f)    end = juce::jmax (end, (double) d.get (knockDecay) * 6.9);
        end = juce::jlimit (0.08, juce::jmin (3.5, maxSeconds), end);

        const auto n = (int) std::ceil (end * rate);
        juce::AudioBuffer<float> out (1, n);
        auto* y = out.getWritePointer (0);

        const auto f0 = (double) d.get (note), glideAmt = (double) d.get (glide), glideT = (double) d.get (glideTime);
        const auto bLevel = d.get (body);
        const auto bDecay = (double) d.get (bodyDecay), len = (double) d.get (length);
        const auto drv = 1.0f + d.get (drive) * 12.0f, a = d.get (asym), clipMode = d.get (clipType);
        const auto knk = d.get (knock) * 0.35f;
        const auto kDecay = (double) d.get (knockDecay);
        const auto clk = d.get (click), nLevel = d.get (noise);
        const auto nDecay = (double) d.get (noiseDecay);
        const auto burst = d.get (bursts);

        // Bruit filtré : passe-bande (filtre à variable d'état), plus ou moins large.
        const auto fc = juce::jmin ((double) d.get (noiseFreq), rate * 0.45);
        const auto g = std::tan (juce::MathConstants<double>::pi * fc / rate);
        const auto width = (double) d.get (noiseWidth);
        const auto k = 1.0 / (0.5 + (1.0 - width) * 8.0);
        const auto a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1, a3 = g * a2;
        double ic1 = 0.0, ic2 = 0.0;
        const auto hpCoeff = (float) std::exp (-juce::MathConstants<double>::twoPi * 2000.0 / rate);
        float clickLp = 0.0f;

        const auto shape = [drv, a, clipMode] (float x)
        {
            const auto z = (x + a) * drv, z0 = a * drv;
            const auto softOf = [&] { return (std::tanh (z) - std::tanh (z0)) / std::tanh (drv); };
            const auto hardOf = [&] { return juce::jlimit (-1.0f, 1.0f, z) - juce::jlimit (-1.0f, 1.0f, z0); };
            const auto foldOf = [&] { return std::sin (juce::MathConstants<float>::halfPi * z) - std::sin (juce::MathConstants<float>::halfPi * z0); };
            if (clipMode <= 0.001f) return softOf();
            if (clipMode < 1.0f)    return softOf() * (1.0f - clipMode) + hardOf() * clipMode;
            if (clipMode <= 1.001f) return hardOf();
            return hardOf() * (2.0f - clipMode) + foldOf() * (clipMode - 1.0f);
        };

        // Enveloppes exponentielles calculées par multiplication (rapide).
        const auto decayStep = [rate] (double seconds) { return std::exp (-1.0 / (seconds * rate)); };
        const auto glideStep = decayStep (glideT), bodyStep = decayStep (bDecay), knockStep = decayStep (kDecay);
        const auto clickStep = decayStep (0.002), noiseStep = decayStep (nDecay), attackStep = decayStep (0.0008);
        double glideEnv = 1.0, bodyEnv = 1.0, knockEnv = 1.0, clickEnv = 1.0, noiseEnv = 1.0, attackEnv = 1.0;

        Noise rnd { seed * 2654435761u + 12345u };
        double phase = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const auto t = (double) i / rate;
            const auto f = f0 * (1.0 + glideAmt * glideEnv);
            phase += juce::MathConstants<double>::twoPi * f / rate;
            if (phase > 1.0e6) phase = std::fmod (phase, juce::MathConstants<double>::twoPi);

            float x = 0.0f;
            if (bodyOn)
            {
                const auto amp = bodyEnv * juce::jlimit (0.0, 1.0, (len - t) / 0.04 + 1.0);
                x += bLevel * (float) (std::sin (phase) * amp);
            }
            if (knk > 0.0f)
            {
                // Triangle à l'octave du corps.
                const auto u = phase * 2.0 / juce::MathConstants<double>::twoPi + 0.25;
                const auto tri = 1.0 - 4.0 * std::abs (u - std::floor (u) - 0.5);
                x += knk * (float) (tri * knockEnv);
            }
            if (clk > 0.0f && t < 0.02)
            {
                const auto w = rnd.next();
                clickLp = w + hpCoeff * (clickLp - w);
                x += clk * (w - clickLp) * (float) clickEnv * 1.5f;
            }

            auto s = shape (x);

            if (nLevel > 0.0f)
            {
                const auto w = (double) rnd.next();
                const auto v3 = w - ic2;
                const auto v1 = a1 * ic1 + a2 * v3;
                const auto v2 = ic2 + a2 * ic1 + a3 * v3;
                ic1 = 2.0 * v1 - ic1;
                ic2 = 2.0 * v2 - ic2;
                const auto band = v1 * k * 1.6, high = w - k * v1 - v2;
                const auto filtered = band * (1.0 - width) + high * width;

                auto env = noiseEnv;
                if (burst > 0.0f)
                {
                    double b = 0.0;
                    for (int j = 0; j < 3; ++j)
                        if (t >= 0.0105 * j)
                            b = juce::jmax (b, std::exp (-(t - 0.0105 * j) / 0.0035));
                    if (t >= 0.021)
                        b = juce::jmax (b, std::exp (-(t - 0.021) / nDecay));
                    env = env * (1.0 - burst) + b * burst;
                }
                s += nLevel * (float) (filtered * env);
            }

            y[i] = s * (float) (1.0 - attackEnv);
            glideEnv *= glideStep; bodyEnv *= bodyStep; knockEnv *= knockStep;
            clickEnv *= clickStep; noiseEnv *= noiseStep; attackEnv *= attackStep;
        }

        // Volume : même niveau perçu (énergie des 300 premières ms), sans dépasser -0,3 dBFS.
        const auto m = juce::jmin (n, (int) (0.3 * rate));
        double e = 0.0;
        for (int i = 0; i < m; ++i)
            e += (double) y[i] * y[i];
        const auto rms = std::sqrt (e / juce::jmax (1, m));
        if (rms > 1.0e-9)
            out.applyGain ((float) (0.28 / rms));
        const auto peak = out.getMagnitude (0, n);
        if (peak > 0.966f)
            out.applyGain (0.966f / peak);
        return out;
    }

    juce::AudioBuffer<float> toMono44k (const juce::AudioBuffer<float>& in, double rate)
    {
        const auto n = in.getNumSamples();
        juce::AudioBuffer<float> mono (1, juce::jmax (1, n));
        mono.clear();
        for (int c = 0; c < in.getNumChannels(); ++c)
            mono.addFrom (0, 0, in, c, 0, n, 1.0f / (float) juce::jmax (1, in.getNumChannels()));
        if (std::abs (rate - renderRate) < 1.0)
            return mono;
        const auto ratio = rate / renderRate;
        const auto outN = (int) ((double) n / ratio);
        juce::AudioBuffer<float> res (1, juce::jmax (1, outN));
        juce::LagrangeInterpolator interp;
        interp.process (ratio, mono.getReadPointer (0), res.getWritePointer (0), outN);
        return res;
    }

    constexpr int numBands = 24;   // bandes du portrait (MSVC : hors des lambdas)

    juce::uint32 hashOf (const juce::String& s)
    {
        juce::uint32 h = 2166136261u;
        for (auto c : s)
            h = (h ^ (juce::uint32) c) * 16777619u;
        return h;
    }
}

//==============================================================================
const ParamInfo& info (int p)        { return params[(size_t) juce::jlimit (0, numParams - 1, p)]; }

Family familyOf (int category)
{
    switch (category)
    {
        case Category::kick:      return Family::kick;
        case Category::snare:     return Family::snare;
        case Category::clap:      return Family::clap;
        case Category::closedHat:
        case Category::openHat:
        case Category::cymbal:    return Family::hat;
        case Category::bass808:   return Family::bass808;
        case Category::tom:       return Family::tom;
        default:                  return Family::perc;
    }
}

juce::String familyName (Family f)
{
    switch (f)
    {
        case Family::kick:    return "Kick";
        case Family::snare:   return "Snare";
        case Family::clap:    return "Clap";
        case Family::hat:     return "Charley / cymbale";
        case Family::bass808: return "808";
        case Family::tom:     return "Tom";
        case Family::perc:    break;
    }
    return "Percussion";
}

void Dna::set (int p, float value)   { v[(size_t) p] = clampTo (p, value); }

float Dna::norm (int p) const
{
    const auto& i = params[(size_t) p];
    const auto x = get (p);
    if (i.log)
        return std::log (x / i.min) / std::log (i.max / i.min);
    return (x - i.min) / (i.max - i.min);
}

void Dna::setNorm (int p, float u)
{
    const auto& i = params[(size_t) p];
    u = juce::jlimit (0.0f, 1.0f, u);
    set (p, i.log ? i.min * std::pow (i.max / i.min, u) : i.min + u * (i.max - i.min));
}

juce::String Dna::toString() const
{
    juce::StringArray parts;
    parts.add ("v1");
    parts.add (juce::String ((int) family));
    for (auto x : v)
        parts.add (juce::String (x, 5));
    return parts.joinIntoString (" ");
}

bool Dna::fromString (const juce::String& s, Dna& d)
{
    const auto parts = juce::StringArray::fromTokens (s, " ", "");
    if (parts.size() != 2 + numParams || parts[0] != "v1")
        return false;
    d.family = (Family) juce::jlimit (0, (int) Family::perc, parts[1].getIntValue());
    for (int p = 0; p < numParams; ++p)
        d.set (p, parts[2 + p].getFloatValue());
    return true;
}

Dna Dna::defaults (Family f)
{
    //                         note  glide gT    body bDec  len   drv   asym clip knk  kDec  clk   nse   nDec  nFrq    nWid burst
    std::array<float, numParams> v;
    switch (f)
    {
        case Family::kick:    v = { 55,   2.5f, 0.03f, 1,  0.25f, 0.5f, 0.3f, 0,   0,   0.2f, 0.02f, 0.2f, 0.05f, 0.02f, 4000,  0.8f, 0 }; break;
        case Family::snare:   v = { 190,  0.5f, 0.02f, 0.6f, 0.08f, 0.3f, 0.2f, 0, 0,   0.1f, 0.02f, 0.3f, 0.8f, 0.15f, 3500,  0.7f, 0 }; break;
        case Family::clap:    v = { 900,  0,    0.02f, 0.05f, 0.02f, 0.1f, 0.2f, 0, 0,  0,    0.02f, 0.1f, 1,    0.18f, 1500,  0.4f, 0.8f }; break;
        case Family::hat:     v = { 400,  0,    0.02f, 0,  0.02f, 0.05f, 0.1f, 0,  0,   0,    0.02f, 0.3f, 1,    0.05f, 9000,  0.6f, 0 }; break;
        case Family::bass808: v = { 50,   1.5f, 0.03f, 1,  1.0f,  1.2f, 0.4f, 0,   0,   0,    0.03f, 0.05f, 0,   0.02f, 3000,  0.5f, 0 }; break;
        case Family::tom:     v = { 120,  0.8f, 0.03f, 1,  0.2f,  0.5f, 0.2f, 0,   0,   0.2f, 0.02f, 0.2f, 0.1f, 0.03f, 3000,  0.5f, 0 }; break;
        case Family::perc:
        default:              v = { 400,  0.2f, 0.02f, 0.8f, 0.1f, 0.3f, 0.2f, 0,  0,   0.2f, 0.02f, 0.3f, 0.3f, 0.05f, 3000,  0.5f, 0 }; break;
    }
    Dna d;
    d.family = f;
    for (int p = 0; p < numParams; ++p)
        d.set (p, v[(size_t) p]);
    return d;
}

juce::AudioBuffer<float> render (const Dna& d, juce::uint32 seed)    { return renderImpl (d, seed, 3.5); }

//==============================================================================
std::vector<float> portrait (const juce::AudioBuffer<float>& audio, double rate)
{
    constexpr int order = 11, N = 1 << order, hop = N / 2;
    const auto mono = toMono44k (audio, rate);
    const auto* x = mono.getReadPointer (0);
    const auto n = mono.getNumSamples();

    // Même niveau perçu avant comparaison.
    const auto m = juce::jmin (n, (int) (0.3 * renderRate));
    double e = 0.0;
    for (int i = 0; i < m; ++i)
        e += (double) x[i] * x[i];
    const auto gain = (float) (1.0 / (std::sqrt (e / juce::jmax (1, m)) + 1.0e-6));

    static const auto edges = []
    {
        std::array<double, numBands + 1> r {};
        for (int b = 0; b <= numBands; ++b)
            r[(size_t) b] = 30.0 * std::pow (12000.0 / 30.0, (double) b / numBands);
        return r;
    }();

    juce::dsp::FFT fft (order);
    std::vector<float> frame ((size_t) N * 2), window ((size_t) N);
    for (int i = 0; i < N; ++i)
        window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) (N - 1));

    const auto frames = (int) (1.2 * renderRate - N) / hop;
    std::vector<float> out ((size_t) (frames * numBands), 0.0f);
    float maxDb = -200.0f;
    for (int f = 0; f < frames; ++f)
    {
        std::fill (frame.begin(), frame.end(), 0.0f);
        for (int i = 0; i < N; ++i)
        {
            const auto at = f * hop + i;
            frame[(size_t) i] = at < n ? x[at] * gain * window[(size_t) i] : 0.0f;
        }
        fft.performFrequencyOnlyForwardTransform (frame.data(), true);
        for (int b = 0; b < numBands; ++b)
        {
            const auto lo = juce::jmax (1, (int) (edges[(size_t) b] * N / renderRate));
            const auto hi = juce::jmax (lo + 1, (int) (edges[(size_t) b + 1] * N / renderRate));
            double sum = 0.0;
            for (int k = lo; k < hi && k <= N / 2; ++k)
                sum += (double) frame[(size_t) k] * frame[(size_t) k];
            const auto db = (float) (10.0 * std::log10 (sum + 1.0e-9));
            out[(size_t) (f * numBands + b)] = db;
            maxDb = juce::jmax (maxDb, db);
        }
    }
    for (auto& v : out)
        v = juce::jmax (v, maxDb - 40.0f);
    return out;
}

float distance (const std::vector<float>& a, const std::vector<float>& b)
{
    // Bandes pondérées vers les fréquences où l'oreille est la plus sensible.
    static const auto weights = []
    {
        std::array<float, 24> w {};
        const float xs[] = { std::log10 (30.0f), std::log10 (100.0f), std::log10 (300.0f), std::log10 (1000.0f), std::log10 (4000.0f), std::log10 (12000.0f) };
        const float ys[] = { 0.3f, 0.6f, 1.0f, 1.2f, 1.2f, 0.8f };
        for (int b = 0; b < 24; ++b)
        {
            const auto lo = 30.0 * std::pow (400.0, b / 24.0), hi = 30.0 * std::pow (400.0, (b + 1) / 24.0);
            const auto c = (float) std::log10 (std::sqrt (lo * hi));
            int j = 0;
            while (j < 4 && c > xs[j + 1]) ++j;
            const auto t = juce::jlimit (0.0f, 1.0f, (c - xs[j]) / (xs[j + 1] - xs[j]));
            w[(size_t) b] = ys[j] + t * (ys[j + 1] - ys[j]);
        }
        return w;
    }();
    const auto n = juce::jmin (a.size(), b.size());
    if (n == 0)
        return 0.0f;
    double sum = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        const auto d = (double) (a[i] - b[i]) * weights[i % 24];
        sum += d * d;
    }
    return (float) std::sqrt (sum / (double) n);
}

float targetDistance (int intensity)
{
    return 1.4f + 0.62f * (float) juce::jlimit (1, 10, intensity);
}

//==============================================================================
Dna measure (const juce::AudioBuffer<float>& audio, double rate, Family family, const std::function<bool()>& shouldStop)
{
    auto d = Dna::defaults (family);
    auto mono = toMono44k (audio, rate);
    auto n = mono.getNumSamples();
    if (n < 64)
        return d;

    // Début réel du son.
    const auto peak = mono.getMagnitude (0, n);
    if (peak <= 0.0f)
        return d;
    const auto first = dko::sampletools::firstSoundSample (mono.getReadPointer (0), n, peak * 0.02f);
    if (first > 0 && first < n - 64)
    {
        juce::AudioBuffer<float> trimmed (1, n - first);
        trimmed.copyFrom (0, 0, mono, 0, first, n - first);
        mono = std::move (trimmed);
        n = mono.getNumSamples();
    }
    const auto* x = mono.getReadPointer (0);
    const auto sr = renderRate;

    // Enveloppe (paquets de 5 ms) : longueur jusqu'à -40 dB, chute du corps.
    const int hopE = (int) (0.005 * sr);
    std::vector<float> env;
    for (int i = 0; i + hopE <= n; i += hopE)
        env.push_back (mono.getRMSLevel (0, i, hopE));
    if (env.empty())
        return d;
    const auto envMax = *std::max_element (env.begin(), env.end());
    int last = 0;
    for (int i = 0; i < (int) env.size(); ++i)
        if (env[(size_t) i] > envMax * 0.01f)
            last = i;
    const auto tend = (float) (last + 1) * 0.005f;
    d.set (length, tend);
    {
        const auto ia = juce::jmin ((int) env.size() - 1, 10), ib = juce::jmax (ia + 1, juce::jmin ((int) env.size() - 1, (int) (tend * 0.8f / 0.005f)));
        if (ib > ia && env[(size_t) ia] > 1.0e-6f && env[(size_t) ib] > 1.0e-6f)
        {
            const auto slope = (20.0f * std::log10 (env[(size_t) ib]) - 20.0f * std::log10 (env[(size_t) ia])) / ((float) (ib - ia) * 0.005f);
            if (slope < -0.5f)
                d.set (bodyDecay, -8.686f / slope);
        }
        d.set (noiseDecay, juce::jmax (0.01f, tend / 6.0f));
    }

    // Hauteur : après l'attaque, puis au tout début (départ du glissement).
    const auto pitchOf = [&] (double from, double len)
    {
        const auto a = (int) (from * sr), m = juce::jmin (n - a, (int) (len * sr));
        return m > 512 ? dko::sampletools::detectPitch (x + a, m, sr) : 0.0;
    };
    const auto tonal = family != Family::hat && family != Family::clap;
    const auto f0 = tonal ? pitchOf (tend > 0.35f ? 0.1 : 0.03, 0.4) : 0.0;
    if (f0 > 0.0)
    {
        d.set (note, (float) f0);
        const auto fAttack = pitchOf (0.0, juce::jmax (0.03, 2.5 / f0));
        d.set (glide, fAttack > f0 * 1.04 ? (float) ((fAttack / f0 - 1.0) * 1.6) : 0.0f);
    }
    else if (tonal)
    {
        d.set (body, 0.4f);
        d.set (noise, 0.7f);
    }

    // Puis on rapproche le son créé de l'original, à l'oreille (petite recherche au hasard).
    const auto target = portrait (mono, sr);
    auto best = d;
    auto bestDist = distance (portrait (renderImpl (best, 1, 1.3), sr), target);
    std::mt19937 rng (hashOf (juce::String (n) + juce::String (peak)));
    std::normal_distribution<float> gauss (0.0f, 1.0f);
    std::uniform_int_distribution<int> pick (0, numParams - 1);
    const auto weights = weightsOf (family);

    constexpr int iterations = 220;
    for (int it = 0; it < iterations; ++it)
    {
        if (shouldStop != nullptr && shouldStop())
            break;
        auto c = best;
        const auto spread = 0.2f * (1.0f - (float) it / iterations) + 0.03f;
        const auto changes = 1 + it % 3;
        for (int j = 0; j < changes; ++j)
        {
            auto p = pick (rng);
            if (p == glideTime || (p == note && f0 > 0.0) || (p != glide && weights[(size_t) p] <= 0.0f && p != body && p != noise))
                p = noise;
            c.setNorm (p, c.norm (p) + gauss (rng) * spread * (p == glide ? 0.4f : 1.0f));
        }
        const auto dist = distance (portrait (renderImpl (c, 1, 1.3), sr), target);
        if (dist < bestDist)
        {
            bestDist = dist;
            best = c;
        }
    }
    return best;
}

//==============================================================================
std::vector<Dna> mutate (const Dna& seed, int intensity, int count, const std::array<bool, numParams>& locked,
                         juce::uint32 generation, const std::function<bool()>& shouldStop)
{
    intensity = juce::jlimit (1, 10, intensity);
    const auto target = targetDistance (intensity);
    const auto weights = weightsOf (seed.family);
    const auto origin = portrait (renderImpl (seed, 1, 1.3), renderRate);

    std::mt19937 rng (hashOf (seed.toString()) ^ ((juce::uint32) intensity * 7919u) ^ (generation * 104729u));
    std::normal_distribution<float> gauss (0.0f, 1.0f);

    std::vector<int> free;
    for (int p = 0; p < numParams; ++p)
        if (! locked[(size_t) p] && weights[(size_t) p] > 0.0f && info (p).group != groupFixed)
            free.push_back (p);
    if (free.empty())
        return std::vector<Dna> ((size_t) juce::jmax (0, count), seed);

    struct Candidate { Dna dna; std::vector<float> portrait; float dist; };
    std::vector<Candidate> candidates;
    const auto numDirections = juce::jmax (12, count * 2);

    for (int c = 0; c < numDirections; ++c)
    {
        if (shouldStop != nullptr && shouldStop())
            break;

        // Direction au hasard, pondérée par ce qui s'entend sur cette famille.
        std::array<float, numParams> dir {};
        float len = 0.0f;
        for (auto p : free)
        {
            dir[(size_t) p] = gauss (rng) * weights[(size_t) p];
            len += dir[(size_t) p] * dir[(size_t) p];
        }
        len = std::sqrt (juce::jmax (1.0e-6f, len));
        const auto make = [&] (float amount)
        {
            auto d = seed;
            for (auto p : free)
                d.setNorm (p, seed.norm (p) + dir[(size_t) p] / len * amount);
            return d;
        };

        // Ampleur réglée (dichotomie) pour tomber sur l'écart entendu visé.
        float lo = 0.0f, hi = 2.5f;
        Candidate best { seed, origin, 0.0f };
        for (int step = 0; step < 8; ++step)
        {
            const auto mid = 0.5f * (lo + hi);
            auto d = make (mid);
            auto pt = portrait (renderImpl (d, 1, 1.3), renderRate);
            const auto dist = distance (pt, origin);
            if (std::abs (dist - target) < std::abs (best.dist - target))
                best = { d, std::move (pt), dist };
            if (dist < target) lo = mid;
            else               hi = mid;
        }
        candidates.push_back (std::move (best));
    }

    // On garde des variantes différentes entre elles (pas toutes dans la même direction) :
    // d'abord la plus proche de l'écart visé, puis à chaque fois la plus éloignée des déjà choisies.
    std::vector<int> good;
    for (int i = 0; i < (int) candidates.size(); ++i)
        if (std::abs (candidates[(size_t) i].dist - target) < target * 0.3f)
            good.push_back (i);
    if ((int) good.size() < count)
    {
        good.clear();
        for (int i = 0; i < (int) candidates.size(); ++i)
            good.push_back (i);
    }

    std::vector<int> chosen;
    if (! good.empty())
    {
        auto first = good[0];
        for (auto i : good)
            if (std::abs (candidates[(size_t) i].dist - target) < std::abs (candidates[(size_t) first].dist - target))
                first = i;
        chosen.push_back (first);
    }
    while ((int) chosen.size() < count && chosen.size() < good.size())
    {
        int bestIndex = -1;
        float bestScore = -1.0f;
        for (auto i : good)
        {
            if (std::find (chosen.begin(), chosen.end(), i) != chosen.end())
                continue;
            float nearest = 1.0e9f;
            for (auto c : chosen)
                nearest = juce::jmin (nearest, distance (candidates[(size_t) i].portrait, candidates[(size_t) c].portrait));
            if (nearest > bestScore)
            {
                bestScore = nearest;
                bestIndex = i;
            }
        }
        if (bestIndex < 0)
            break;
        chosen.push_back (bestIndex);
    }

    std::vector<Dna> out;
    for (auto i : chosen)
        out.push_back (candidates[(size_t) i].dna);
    while ((int) out.size() < count)
        out.push_back (seed);
    return out;
}

//==============================================================================
bool writeWav (const juce::AudioBuffer<float>& audio, double rate, const juce::File& file)
{
    file.getParentDirectory().createDirectory();
    file.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
    auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}
                                                  .withSampleRate (rate)
                                                  .withNumChannels (audio.getNumChannels())
                                                  .withBitsPerSample (24));
    return writer != nullptr && writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
}
} // namespace dko::synth
