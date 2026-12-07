#include "SequencerEngine.h"

namespace
{
    constexpr float chokeFadeSeconds = 0.006f;

    constexpr int loopCrossfade = 256;           // échantillons de fondu au point de boucle
}

void SequencerEngine::prepare (double sampleRate)
{
    rate = sampleRate > 0.0 ? sampleRate : 44100.0;
    const juce::dsp::ProcessSpec spec { rate, (juce::uint32) chunk, 1 };

    for (auto& v : voices)
    {
        v.filter.prepare (spec);
        v.filter.reset();
        v.active = false;
    }
}

void SequencerEngine::setSnapshot (std::shared_ptr<const EngineSnapshot> s)
{
    if (s != nullptr)
        for (size_t k = 0; k < 2; ++k)
        {
            fxReturn[k] = s->kit.fx[k].ret;
            fxSeparate[k] = s->kit.fx[k].separate;
        }

    {
        const juce::SpinLock::ScopedLockType sl (lock);
        std::swap (snapshot, s);
    }
    // L'ancienne copie est libérée ici, sur le fil de l'interface.
}

std::shared_ptr<const EngineSnapshot> SequencerEngine::getSnapshot() const
{
    const juce::SpinLock::ScopedLockType sl (lock);
    return snapshot;
}

void SequencerEngine::setInternalPlaying (bool shouldPlay)
{
    if (shouldPlay && ! internalPlaying.load())
        restartInternal = true;
    internalPlaying = shouldPlay;
}

void SequencerEngine::trigger (int trackIndex, float velocity)
{
    const auto scope = triggerFifo.write (1);
    if (scope.blockSize1 > 0)
        triggers[(size_t) scope.startIndex1] = { trackIndex, velocity };
}

float SequencerEngine::getActivity (int trackIndex) const
{
    return juce::isPositiveAndBelow (trackIndex, (int) activity.size()) ? activity[(size_t) trackIndex].load() : 0.0f;
}

void SequencerEngine::start (Voice& v, const EngineSnapshot& s, int index, float velocity, int tune) noexcept
{
    const auto* data = juce::isPositiveAndBelow (index, (int) s.samples.size()) ? s.samples[(size_t) index].get() : nullptr;
    const auto& t = s.kit.tracks[(size_t) index];

    // Groupe de coupure : les autres pistes du groupe s'éteignent vite (sans clic).
    if (t.choke > 0)
        for (int i = 0; i < (int) s.kit.tracks.size() && i < (int) voices.size(); ++i)
            if (i != index && s.kit.tracks[(size_t) i].choke == t.choke && voices[(size_t) i].active)
                voices[(size_t) i].fading = true;

    activity[(size_t) index] = 1.0f;

    if (data == nullptr || data->forward.getNumSamples() == 0)
        return;

    v.data = data;
    v.reversed = t.reverse;

    // Marqueurs de la fenêtre « Édition du son » (fractions), placés dans le tampon lu.
    const auto L = (double) juce::jmax (1, data->forward.getNumSamples() - 1);
    const auto& e = t.edit;
    const auto lo = juce::jlimit (0.0, 1.0, (double) e.start), hi = juce::jlimit (lo, 1.0, (double) e.end);
    const auto ls = juce::jlimit (lo, hi, (double) e.loopStart), le = juce::jlimit (ls, hi, (double) e.loopEnd);
    if (! t.reverse) { v.from = lo * L; v.to = hi * L; v.loopFrom = ls * L; v.loopTo = le * L; }
    else             { v.from = (1.0 - hi) * L; v.to = (1.0 - lo) * L; v.loopFrom = (1.0 - le) * L; v.loopTo = (1.0 - ls) * L; }
    v.loop = e.loop && (v.loopTo - v.loopFrom) > 2.0 * loopCrossfade;
    v.released = false;
    v.ratio = std::pow (2.0, ((double) t.pitch + (double) tune + (double) t.detune * 0.01) / 12.0) * data->rate / rate;
    v.envRatio = 1.0;
    v.releasedAge = -1;
    v.panOffset = t.randomPan > 0.0f ? (random.nextFloat() * 2.0f - 1.0f) * t.randomPan : 0.0f;
    v.pos = v.from;
    v.age = 0;
    v.velocity = juce::jlimit (0.0f, 1.0f, velocity);
    v.fade = 1.0f;
    v.fading = false;
    v.active = true;
}

void SequencerEngine::render (const Outputs& out, int numSamples, const Host& host, const juce::MidiBuffer& midi) noexcept
{
    if (hostPlaying.load() && ! host.playing)
        internalPlaying = false;              // Ableton s'arrête : le plugin aussi (une seule lecture)
    hostPlaying = host.playing;
    hostBpm = host.bpm;

    const juce::SpinLock::ScopedTryLockType sl (lock);
    if (! sl.isLocked() || snapshot == nullptr)
        return;

    const auto& s = *snapshot;
    const auto& kit = s.kit;
    const auto numTracks = juce::jmin ((int) kit.tracks.size(), (int) voices.size());

    // Qui donne le tempo et la position : Ableton (synchro + lecture), sinon la lecture interne.
    const auto followHost = kit.sync && host.playing;
    const auto internal = internalPlaying.load();
    const auto bpm = followHost ? (host.bpm > 0.0 ? host.bpm : kit.tempo)
                                : (kit.sync && host.bpm > 0.0 ? host.bpm : kit.tempo);
    const auto isRunning = followHost || internal;
    running = isRunning;
    currentBpm = bpm;

    if (restartInternal.exchange (false))
        internalPpq = 0.0;

    const auto ppqPerSample = bpm / 60.0 / rate;
    auto ppq = followHost ? host.ppq : internalPpq;

    // Déclenchements depuis l'interface : en début de bloc.
    std::array<std::pair<int, float>, 64> uiTriggers {};
    int numUi = 0;
    {
        const auto scope = triggerFifo.read (triggerFifo.getNumReady());
        for (int i = 0; i < scope.blockSize1; ++i) uiTriggers[(size_t) numUi++] = triggers[(size_t) (scope.startIndex1 + i)];
        for (int i = 0; i < scope.blockSize2; ++i) uiTriggers[(size_t) numUi++] = triggers[(size_t) (scope.startIndex2 + i)];
    }

    for (int done = 0; done < numSamples; )
    {
        const auto n = juce::jmin (chunk, numSamples - done);
        const auto p0 = ppq, p1 = ppq + n * ppqPerSample;

        for (int i = 0; i < numTracks; ++i)
        {
            const auto& t = kit.tracks[(size_t) i];
            std::array<Event, 32> events {};
            int count = 0;
            const auto add = [&] (int offset, float vel, int tune, bool release)
            {
                if (count < (int) events.size())
                    events[(size_t) count++] = { juce::jlimit (0, n - 1, offset), vel, tune, release };
            };

            // Transport arrêté : les sons en boucle sortent de leur boucle.
            if (wasRunning && ! isRunning && done == 0)
                voices[(size_t) i].released = true;

            if (isRunning)
            {
                const auto first = (juce::int64) std::floor (p0 * 4.0) - 2;
                const auto last = (juce::int64) std::floor (p1 * 4.0) + 1;
                for (auto k = first; k <= last; ++k)
                {
                    const auto pos = kit.locate (k);
                    const auto v = t.stepAt (pos.pattern, pos.step);
                    if (v <= 0.0f)
                        continue;

                    const auto timing = kit.timingOf (t, k, bpm);
                    const auto rolls = t.rollAt (pos.pattern, pos.step);
                    const auto tune = t.tuneAt (pos.pattern, pos.step);
                    for (int r = 0; r < rolls; ++r)
                    {
                        // Roulement : la case est rejouée 2 à 4 fois, à intervalles égaux.
                        const auto when = ((double) k + timing.offset + (double) r / rolls) * 0.25;
                        if (when >= p0 && when < p1)
                            add ((int) ((when - p0) / ppqPerSample), v * kit.accentAt (pos.step) * timing.velocity, tune, false);
                    }
                }
            }

            for (const auto m : midi)
            {
                const auto msg = m.getMessage();
                if (msg.getNoteNumber() != t.note || m.samplePosition < done || m.samplePosition >= done + n)
                    continue;
                if (msg.isNoteOn())
                    add (m.samplePosition - done, msg.getFloatVelocity(), 0, false);
                else if (msg.isNoteOff())
                    add (m.samplePosition - done, 0.0f, 0, true);     // note relâchée : fin de la boucle
            }

            if (done == 0)
                for (int u = 0; u < numUi; ++u)
                    if (uiTriggers[(size_t) u].first == i)
                    {
                        const auto vel = uiTriggers[(size_t) u].second;
                        add (0, juce::jmax (0.0f, vel), 0, vel < 0.0f);   // vélocité négative : relâchement
                    }

            std::sort (events.begin(), events.begin() + count, [] (const Event& a, const Event& b) { return a.offset < b.offset; });
            renderTrack (i, s, voices[(size_t) i], events.data(), count, out, done, n);
        }

        if (isRunning)
            currentStep = (juce::int64) std::floor (p1 * 4.0);
        wasRunning = isRunning;

        ppq = p1;
        done += n;
    }

    if (internal && ! followHost)
        internalPpq = ppq;

    // Les témoins d'activité s'éteignent doucement.
    const auto decay = (float) std::exp (-(double) numSamples / (rate * 0.12));
    for (int i = 0; i < numTracks; ++i)
        activity[(size_t) i] = activity[(size_t) i].load() * decay;
}

void SequencerEngine::renderTrack (int index, const EngineSnapshot& s, Voice& v, const Event* events, int numEvents,
                                   const Outputs& out, int at, int n) noexcept
{
    const auto& t = s.kit.tracks[(size_t) index];
    const auto* expected = juce::isPositiveAndBelow (index, (int) s.samples.size()) ? s.samples[(size_t) index].get() : nullptr;

    // Le son de la piste a changé (ou la piste a bougé) : l'ancienne voix s'arrête.
    if (v.active && v.data != expected)
        v.active = false;

    if (! v.active && numEvents == 0)
        return;

    trackBuffer.clear (0, n);
    auto* L = trackBuffer.getWritePointer (0);
    auto* R = trackBuffer.getWritePointer (1);

    const auto attackSamples = (double) t.attack * 0.1 * rate;
    const auto decaySeconds = t.decay >= 0.999f ? -1.0 : 0.01 + (double) (t.decay * t.decay) * 2.0;
    const auto exponent = 0.5 + (double) t.curve * 3.5;
    const auto fadeStep = 1.0f / (chokeFadeSeconds * (float) rate);
    const auto& ed = t.edit;
    const auto& pe = t.pitchEnv;
    const auto fadeInSamples = (double) ed.fadeIn * 0.001 * rate;
    const auto editGain = juce::Decibels::decibelsToGain (ed.gain) * (ed.invert ? -1.0f : 1.0f);

    int e = 0;
    for (int i = 0; i < n; ++i)
    {
        while (e < numEvents && events[e].offset <= i)
        {
            const auto& ev = events[e++];
            if (ev.release) { if (! v.released) v.releasedAge = v.age; v.released = true; }
            else            start (v, s, index, ev.velocity, ev.tune);
        }

        if (! v.active || v.data == nullptr)
            continue;

        const auto& buf = v.reversed ? v.data->reversed : v.data->forward;
        const auto len = buf.getNumSamples();
        const auto chans = buf.getNumChannels();
        const auto* a = buf.getReadPointer (0);
        const auto* b = buf.getReadPointer (juce::jmin (1, chans - 1));

        // Boucle : arrivé à la fin de la boucle, on revient à son début (tant que la note est tenue).
        const auto looping = v.loop && ! v.released;
        if (looping && v.pos >= v.loopTo)
            v.pos -= (v.loopTo - v.loopFrom);

        const auto p = (int) v.pos;
        if (p >= len - 1 || (! looping && v.pos >= v.to))
        {
            v.active = false;
            continue;
        }

        const auto read = [&] (double at, float& l, float& r)
        {
            const auto q = juce::jlimit (0, len - 2, (int) at);
            const auto f = (float) (at - q);
            l = a[q] + f * (a[q + 1] - a[q]);
            r = b[q] + f * (b[q + 1] - b[q]);
        };

        float l, r;
        read (v.pos, l, r);

        // Fondu au point de boucle : la fin de la boucle se mêle à son début, sans clic.
        if (looping && v.pos > v.loopTo - loopCrossfade)
        {
            const auto w = (float) ((v.pos - (v.loopTo - loopCrossfade)) / loopCrossfade);
            float l2, r2;
            read (v.pos - (v.loopTo - v.loopFrom), l2, r2);
            l = l * (1.0f - w) + l2 * w;
            r = r * (1.0f - w) + r2 * w;
        }

        if (ed.stereo == 1)      std::swap (l, r);
        else if (ed.stereo == 2) l = r = 0.5f * (l + r);

        // Enveloppe : attaque, puis chute plus ou moins sèche jusqu'à la longueur choisie.
        double env = 1.0;
        if (attackSamples > 1.0 && (double) v.age < attackSamples)
            env = (double) v.age / attackSamples;
        if (fadeInSamples > 1.0 && (double) v.age < fadeInSamples)
            env *= (double) v.age / fadeInSamples;
        if (ed.fadeOut > 0.0f && ! looping)
        {
            const auto remain = (v.to - v.pos) / (v.data->rate * (double) ed.fadeOut * 0.001);
            if (remain < 1.0)
                env *= juce::jmax (0.0, remain);
        }
        if (decaySeconds > 0.0)
        {
            const auto tSec = (double) v.age / rate;
            if (tSec >= decaySeconds)
            {
                v.active = false;
                continue;
            }
            env *= std::pow (1.0 - tSec / decaySeconds, exponent);
        }

        if (v.fading)
        {
            v.fade -= fadeStep;
            if (v.fade <= 0.0f)
            {
                v.active = false;
                continue;
            }
        }

        const auto g = (float) env * v.fade * editGain;
        L[i] = l * g;
        R[i] = r * g;

        // Enveloppe de hauteur : recalculée tous les 16 échantillons (inaudible, et léger).
        if (pe.isOn() && (v.age & 15) == 0)
        {
            const auto val = pe.valueAt ((double) v.age / rate, v.releasedAge >= 0 ? (double) v.releasedAge / rate : -1.0);
            v.envRatio = std::exp2 ((double) pe.amount * (double) val / 12.0);
        }

        v.pos += v.ratio * v.envRatio;
        ++v.age;
    }

    // Tonalité : bascule douce entre graves et aigus autour de 700 Hz.
    if (std::abs (t.tone) > 0.01f)
    {
        const auto coeff = (float) std::exp (-juce::MathConstants<double>::twoPi * 700.0 / rate);
        const auto lowGain = 1.0f - 0.8f * t.tone, highGain = 1.0f + 0.8f * t.tone;
        for (int ch = 0; ch < 2; ++ch)
        {
            auto* d = trackBuffer.getWritePointer (ch);
            auto& st = v.toneState[ch];
            for (int i = 0; i < n; ++i)
            {
                st = d[i] + coeff * (st - d[i]);
                d[i] = st * lowGain + (d[i] - st) * highGain;
            }
        }
    }

    // Filtre : à gauche du milieu passe-bas, à droite passe-haut.
    const auto mode = t.filter < -0.02f ? -1 : (t.filter > 0.02f ? 1 : 0);
    if (mode != v.filterMode)
    {
        v.filterMode = mode;
        v.filter.reset();
        v.filter.setType (mode < 0 ? juce::dsp::StateVariableTPTFilterType::lowpass : juce::dsp::StateVariableTPTFilterType::highpass);
    }
    if (mode != 0)
    {
        const auto amount = std::abs (t.filter);
        const auto cutoff = mode < 0 ? 20000.0f * std::pow (100.0f / 20000.0f, amount)
                                     : 20.0f * std::pow (8000.0f / 20.0f, amount);
        v.filter.setCutoffFrequency (juce::jmin (cutoff, (float) rate * 0.45f));
        for (int ch = 0; ch < 2; ++ch)
        {
            auto* d = trackBuffer.getWritePointer (ch);
            for (int i = 0; i < n; ++i)
                d[i] = v.filter.processSample (ch, d[i]);
        }
    }

    // Muet, ou une autre piste en solo : la voix tourne, mais on n'entend rien.
    if (t.mute || (s.anySolo && ! t.solo))
        return;

    const auto gain = dko::Track::gainOf (t.level) * (1.0f - t.velSens * (1.0f - v.velocity));
    const auto angle = (juce::jlimit (-1.0f, 1.0f, t.pan + v.panOffset) + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
    const auto gl = gain * std::cos (angle) * juce::MathConstants<float>::sqrt2;
    const auto gr = gain * std::sin (angle) * juce::MathConstants<float>::sqrt2;

    auto* dest = out.main;
    if (t.output > 0 && t.output <= (int) out.separate.size() && out.separate[(size_t) t.output - 1] != nullptr)
        dest = out.separate[(size_t) t.output - 1];

    if (dest != nullptr)
    {
        const auto chans = dest->getNumChannels();
        if (chans == 1)
        {
            dest->addFrom (0, at, trackBuffer, 0, 0, n, gl * 0.5f);
            dest->addFrom (0, at, trackBuffer, 1, 0, n, gr * 0.5f);
        }
        else if (chans >= 2)
        {
            dest->addFrom (0, at, trackBuffer, 0, 0, n, gl);
            dest->addFrom (1, at, trackBuffer, 1, 0, n, gr);
        }
    }

    const float sendLevels[2] = { t.send1, t.send2 };
    for (int k = 0; k < 2; ++k)
        if (sendLevels[k] > 0.0f && out.sends[k] != nullptr && out.sends[k]->getNumChannels() >= 2)
        {
            out.sends[k]->addFrom (0, at, trackBuffer, 0, 0, n, gl * sendLevels[k]);
            out.sends[k]->addFrom (1, at, trackBuffer, 1, 0, n, gr * sendLevels[k]);
        }
}
