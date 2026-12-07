#include "SequencerEngine.h"

namespace
{
    constexpr float killFadeSeconds = 0.005f;   // micro-fondu d'un son coupé (nouveau coup, groupe, son changé)
    constexpr double startFadeSeconds = 0.0004; // micro-fondu d'entrée automatique (son qui part de zéro)
    constexpr double startFadeLoud = 0.002;     // … et quand le son (ou le marqueur de début) ne part pas de zéro
    constexpr double endFadeSeconds = 0.003;    // micro-fondu de sortie automatique (fin du son ou marqueur de fin)
    constexpr double tailSeconds = 0.4;         // le filtre et la tonalité finissent de sonner après la dernière voix

    constexpr int loopCrossfade = 256;           // échantillons de fondu au point de boucle
}

void SequencerEngine::prepare (double sampleRate)
{
    rate = sampleRate > 0.0 ? sampleRate : 44100.0;

    for (int i = 0; i < dko::Kit::maxTracks; ++i)
    {
        auto& st = states[(size_t) i];
        st.filter.prepare (rate, chunk);
        for (auto& v : st.voices)
            v.active = false;
        st.toneState[0] = st.toneState[1] = 0.0f;
        st.tail = 0;
        st.fresh = true;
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

void SequencerEngine::start (TrackState& st, const EngineSnapshot& s, int index, float velocity, int tune) noexcept
{
    const auto* data = juce::isPositiveAndBelow (index, (int) s.samples.size()) ? s.samples[(size_t) index].get() : nullptr;
    const auto& t = s.kit.tracks[(size_t) index];

    // Groupe de coupure : les autres pistes du groupe s'éteignent vite (sans clic).
    if (t.choke > 0)
        for (int i = 0; i < (int) s.kit.tracks.size() && i < dko::Kit::maxTracks; ++i)
            if (i != index && s.kit.tracks[(size_t) i].choke == t.choke)
                for (auto& other : states[(size_t) i].voices)
                    if (other.active)
                        other.fading = true;

    activity[(size_t) index] = 1.0f;

    if (data == nullptr || data->forward.getNumSamples() == 0)
        return;

    // Voix : en Mono, le coup précédent s'éteint en micro-fondu pendant que le nouveau démarre ;
    // en Poly, les coups se superposent et la plus ancienne voix s'éteint en fondu au-delà du nombre choisi.
    const auto maxPlaying = juce::jlimit (1, maxVoices, t.voices);
    for (;;)
    {
        int playing = 0;
        Voice* oldest = nullptr;
        for (auto& v : st.voices)
            if (v.active && ! v.fading)
            {
                ++playing;
                if (oldest == nullptr || v.order < oldest->order)
                    oldest = &v;
            }
        if (playing < maxPlaying || oldest == nullptr)
            break;
        oldest->fading = true;
    }

    Voice* slot = nullptr;
    for (auto& v : st.voices)
        if (! v.active) { slot = &v; break; }
    if (slot == nullptr)
    {
        // Toutes les places sont prises par des voix qui s'éteignent : on reprend la plus avancée.
        for (auto& v : st.voices)
            if (slot == nullptr || v.fade < slot->fade)
                slot = &v;
    }
    auto& v = *slot;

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
    {
        const auto& buf = t.reverse ? data->reversed : data->forward;
        const auto p0 = juce::jlimit (0, buf.getNumSamples() - 1, (int) v.from);
        auto start0 = 0.0f;
        for (int c = 0; c < buf.getNumChannels(); ++c)
            start0 = juce::jmax (start0, std::abs (buf.getSample (c, p0)));
        v.declick = (start0 > 0.03f ? startFadeLoud : startFadeSeconds) * rate;
    }
    v.age = 0;
    v.velocity = juce::jlimit (0.0f, 1.0f, velocity);
    v.fade = 1.0f;
    v.fading = false;
    v.fresh = true;
    v.order = ++nextOrder;
    v.active = true;
}

void SequencerEngine::render (const Outputs& out, int numSamples, const Host& host, const juce::MidiBuffer& midi) noexcept
{
    if (hostPlaying.load() && ! host.playing)
        internalPlaying = false;              // Ableton s'arrête : le plugin aussi (une seule lecture)
    const auto hostStarted = host.playing && ! hostPlaying.load();
    hostPlaying = host.playing;
    hostBpm = host.bpm;

    const juce::SpinLock::ScopedTryLockType sl (lock);
    if (! sl.isLocked() || snapshot == nullptr)
        return;

    const auto& s = *snapshot;
    const auto& kit = s.kit;
    const auto numTracks = juce::jmin ((int) kit.tracks.size(), dko::Kit::maxTracks);

    // Qui donne le tempo et la position : Ableton (synchro + lecture), sinon la lecture interne.
    const auto followHost = kit.sync && host.playing;
    const auto internal = internalPlaying.load();
    const auto bpm = followHost ? (host.bpm > 0.0 ? host.bpm : kit.tempo)
                                : (kit.sync && host.bpm > 0.0 ? host.bpm : kit.tempo);
    const auto isRunning = followHost || internal;
    running = isRunning;
    currentBpm = bpm;

    if (restartInternal.exchange (false))
    {
        internalPpq = 0.0;
        stepOrigin = 0;
    }

    const auto ppqPerSample = bpm / 60.0 / rate;
    auto ppq = followHost ? host.ppq : internalPpq;

    // Début du tour : la lecture part toujours du pattern choisi (ou du départ choisi dans l'ordre
    // de lecture), calé sur le début de la mesure où Ableton démarre.
    const auto barSteps = (juce::int64) juce::jmax (1, kit.beatsPerBar * (kit.beatUnit == 8 ? 2 : 4));
    const auto barStart = [&] { return (juce::int64) std::floor (std::floor (ppq * 4.0 + 1.0e-6) / (double) barSteps) * barSteps; };
    if (followHost && hostStarted)
        stepOrigin = barStart();
    if (reanchorRequested.exchange (false) && isRunning)
        stepOrigin = barStart();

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
                for (auto& v : states[(size_t) i].voices)
                    v.released = true;

            if (isRunning)
            {
                const auto first = (juce::int64) std::floor (p0 * 4.0) - 2;
                const auto last = (juce::int64) std::floor (p1 * 4.0) + 1;
                for (auto k = first; k <= last; ++k)
                {
                    const auto pos = kit.locate (k - stepOrigin);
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
                            add ((int) ((when - p0) / ppqPerSample), v * kit.accentAt (t, pos.step) * timing.velocity, tune, false);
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
            renderTrack (i, s, states[(size_t) i], events.data(), count, out, done, n);
        }

        if (isRunning)
            currentStep = (juce::int64) std::floor (p1 * 4.0) - stepOrigin;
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

void SequencerEngine::renderTrack (int index, const EngineSnapshot& s, TrackState& st, const Event* events, int numEvents,
                                   const Outputs& out, int at, int n) noexcept
{
    const auto& t = s.kit.tracks[(size_t) index];
    const auto* expected = juce::isPositiveAndBelow (index, (int) s.samples.size()) ? s.samples[(size_t) index].get() : nullptr;

    // Le son de la piste a changé (ou la piste a bougé) : les anciennes voix s'éteignent en fondu.
    bool anyActive = false;
    for (auto& v : st.voices)
        if (v.active)
        {
            if (v.data != expected)
                v.fading = true;
            anyActive = true;
        }

    if (! anyActive && numEvents == 0 && st.tail <= 0)
    {
        st.fresh = true;
        return;
    }

    trackBuffer.clear (0, n);
    auto* L = trackBuffer.getWritePointer (0);
    auto* R = trackBuffer.getWritePointer (1);

    const auto attackSamples = (double) t.attack * 0.1 * rate;
    const auto decaySeconds = t.decay >= 0.999f ? -1.0 : 0.01 + (double) (t.decay * t.decay) * 2.0;
    const auto exponent = 0.5 + (double) t.curve * 3.5;
    const auto killStep = 1.0f / (killFadeSeconds * (float) rate);
    const auto& ed = t.edit;
    const auto& pe = t.pitchEnv;
    const auto userFadeIn = (double) ed.fadeIn * 0.001 * rate;
    const auto endFadeOut = endFadeSeconds * rate;          // en échantillons de sortie
    const auto editGain = juce::Decibels::decibelsToGain (ed.gain) * (ed.invert ? -1.0f : 1.0f);
    const auto invN = 1.0f / (float) n;

    // Déclenchements du bloc : chaque coup démarre au bon échantillon, sur une voix libre.
    // Les voix sont rendues l'une après l'autre ; les coups sont donc posés avant, aux bons instants,
    // en découpant le bloc aux positions des coups.
    int e = 0, from = 0;
    while (from < n)
    {
        while (e < numEvents && events[e].offset <= from)
        {
            const auto& ev = events[e++];
            if (ev.release)
            {
                for (auto& v : st.voices)
                    if (v.active && ! v.released) { v.releasedAge = v.age; v.released = true; }
            }
            else
            {
                start (st, s, index, ev.velocity, ev.tune);
            }
        }
        const auto to = e < numEvents ? juce::jlimit (from + 1, n, events[e].offset) : n;

        for (auto& v : st.voices)
        {
            if (! v.active || v.data == nullptr)
                continue;

            const auto& buf = v.reversed ? v.data->reversed : v.data->forward;
            const auto len = buf.getNumSamples();
            const auto chans = buf.getNumChannels();
            const auto* a = buf.getReadPointer (0);
            const auto* b = buf.getReadPointer (juce::jmin (1, chans - 1));

            // Gains gauche / droite de cette voix : niveau de vélocité et panoramique (pan aléatoire compris),
            // lissés sur le bloc pour qu'un réglage tourné pendant la lecture ne craque pas.
            const auto velGain = 1.0f - t.velSens * (1.0f - v.velocity);
            const auto angle = (juce::jlimit (-1.0f, 1.0f, t.pan + v.panOffset) + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
            const auto targetL = velGain * std::cos (angle) * juce::MathConstants<float>::sqrt2;
            const auto targetR = velGain * std::sin (angle) * juce::MathConstants<float>::sqrt2;
            if (v.fresh) { v.gl = targetL; v.gr = targetR; v.fresh = false; }
            const auto dL = (targetL - v.gl) * invN, dR = (targetR - v.gr) * invN;

            for (int i = from; i < to; ++i)
            {
                v.gl += dL;
                v.gr += dR;

                // Boucle : arrivé à la fin de la boucle, on revient à son début (tant que la note est tenue).
                const auto looping = v.loop && ! v.released;
                if (looping && v.pos >= v.loopTo)
                    v.pos -= (v.loopTo - v.loopFrom);

                const auto p = (int) v.pos;
                if (p >= len - 1 || (! looping && v.pos >= v.to))
                {
                    v.active = false;
                    break;
                }

                const auto read = [&] (double at2, float& l, float& r)
                {
                    const auto q = juce::jlimit (0, len - 2, (int) at2);
                    const auto f = (float) (at2 - q);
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

                // Enveloppe : micro-fondu d'entrée, attaque, puis chute plus ou moins sèche.
                double env = 1.0;
                if (attackSamples > 1.0 && (double) v.age < attackSamples)
                    env = (double) v.age / attackSamples;
                const auto fadeInSamples = juce::jmax (userFadeIn, v.declick);
                if ((double) v.age < fadeInSamples)
                    env *= (double) v.age / fadeInSamples;
                if (! looping)
                {
                    // Micro-fondu de sortie automatique avant la fin du son (ou le marqueur de fin),
                    // plus le fondu de sortie choisi dans « Édition du son ».
                    const auto step = juce::jmax (1.0e-6, v.ratio * v.envRatio);
                    const auto remainOut = (v.to - v.pos) / step;
                    if (remainOut < endFadeOut)
                        env *= juce::jmax (0.0, remainOut / endFadeOut);
                    if (ed.fadeOut > 0.0f)
                    {
                        const auto remain = (v.to - v.pos) / (v.data->rate * (double) ed.fadeOut * 0.001);
                        if (remain < 1.0)
                            env *= juce::jmax (0.0, remain);
                    }
                }
                if (decaySeconds > 0.0)
                {
                    const auto tSec = (double) v.age / rate;
                    if (tSec >= decaySeconds)
                    {
                        v.active = false;
                        break;
                    }
                    env *= std::pow (1.0 - tSec / decaySeconds, exponent);
                }

                if (v.fading)
                {
                    v.fade -= killStep;
                    if (v.fade <= 0.0f)
                    {
                        v.active = false;
                        break;
                    }
                }

                const auto g = (float) env * v.fade * editGain;
                L[i] += l * g * v.gl;
                R[i] += r * g * v.gr;

                // Enveloppe de hauteur : recalculée tous les 16 échantillons (inaudible, et léger).
                if (pe.isOn() && (v.age & 15) == 0)
                {
                    const auto val = pe.valueAt ((double) v.age / rate, v.releasedAge >= 0 ? (double) v.releasedAge / rate : -1.0);
                    v.envRatio = std::exp2 ((double) pe.amount * (double) val / 12.0);
                }

                v.pos += v.ratio * v.envRatio;
                ++v.age;
            }

            // Une voix qui a fini en cours de route laisse ses gains prêts pour la suivante.
            if (! v.active)
                v.fresh = true;
        }

        from = to;
    }

    anyActive = false;
    for (auto& v : st.voices)
        anyActive = anyActive || v.active;
    st.tail = anyActive ? (int) (tailSeconds * rate) : st.tail - n;

    // Tonalité : bascule douce entre graves et aigus autour de 700 Hz.
    if (std::abs (t.tone) > 0.01f)
    {
        const auto coeff = (float) std::exp (-juce::MathConstants<double>::twoPi * 700.0 / rate);
        const auto lowGain = 1.0f - 0.8f * t.tone, highGain = 1.0f + 0.8f * t.tone;
        for (int ch = 0; ch < 2; ++ch)
        {
            auto* d = trackBuffer.getWritePointer (ch);
            auto& state = st.toneState[ch];
            for (int i = 0; i < n; ++i)
            {
                state = d[i] + coeff * (state - d[i]);
                d[i] = state * lowGain + (d[i] - state) * highGain;
            }
        }
    }

    // Filtre (drive + circuit) : à gauche du milieu passe-bas, à droite passe-haut.
    st.filter.process (L, R, n, { t.filter, t.filterType, t.drive, t.resonance, t.keepLow });

    // Muet, ou une autre piste en solo : le son s'éteint (ou revient) en fondu, la voix continue.
    const auto silent = t.mute || (s.anySolo && ! t.solo);
    const auto targetGain = silent ? 0.0f : dko::Track::gainOf (t.level);
    const float targetSend[2] = { silent ? 0.0f : targetGain * t.send1, silent ? 0.0f : targetGain * t.send2 };
    if (st.fresh)
    {
        st.gain = targetGain;
        st.send[0] = targetSend[0];
        st.send[1] = targetSend[1];
        st.fresh = false;
    }

    auto* dest = out.main;
    if (t.output > 0 && t.output <= (int) out.separate.size() && out.separate[(size_t) t.output - 1] != nullptr)
        dest = out.separate[(size_t) t.output - 1];

    if (dest != nullptr)
    {
        const auto chans = dest->getNumChannels();
        if (chans == 1)
        {
            dest->addFromWithRamp (0, at, L, n, st.gain * 0.5f, targetGain * 0.5f);
            dest->addFromWithRamp (0, at, R, n, st.gain * 0.5f, targetGain * 0.5f);
        }
        else if (chans >= 2)
        {
            dest->addFromWithRamp (0, at, L, n, st.gain, targetGain);
            dest->addFromWithRamp (1, at, R, n, st.gain, targetGain);
        }
    }

    for (int k = 0; k < 2; ++k)
    {
        if ((st.send[k] > 0.0f || targetSend[k] > 0.0f) && out.sends[k] != nullptr && out.sends[k]->getNumChannels() >= 2)
        {
            out.sends[k]->addFromWithRamp (0, at, L, n, st.send[k], targetSend[k]);
            out.sends[k]->addFromWithRamp (1, at, R, n, st.send[k], targetSend[k]);
        }
        st.send[k] = targetSend[k];
    }
    st.gain = targetGain;
}
