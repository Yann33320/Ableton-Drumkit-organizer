#include "PreviewPlayer.h"

void PreviewPlayer::prepare (double rate)
{
    if (rate > 0.0)
        hostRate = rate;
}

void PreviewPlayer::play (const juce::AudioBuffer<float>& buffer, double bufferRate, double startSeconds, int id)
{
    auto v = std::make_shared<Voice>();
    v->rate = hostRate.load();

    const auto ratio = bufferRate / v->rate;
    const auto outLength = (int) std::floor (buffer.getNumSamples() / ratio);
    const auto channels = juce::jmin (2, buffer.getNumChannels());

    if (outLength <= 0 || channels == 0)
        return;

    v->data.setSize (channels, outLength);

    for (int ch = 0; ch < channels; ++ch)
    {
        if (std::abs (ratio - 1.0) < 1.0e-6)
        {
            v->data.copyFrom (ch, 0, buffer, ch, 0, outLength);
        }
        else
        {
            juce::LagrangeInterpolator interpolator;
            interpolator.process (ratio, buffer.getReadPointer (ch), v->data.getWritePointer (ch),
                                  outLength, buffer.getNumSamples(), 0);
        }
    }

    const auto start = juce::jlimit<juce::int64> (0, outLength - 1, (juce::int64) (startSeconds * v->rate));

    std::shared_ptr<Voice> old;
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        old = std::exchange (voice, v);
        position = start;
        playingId = id;
        playing = true;
    }
    // old est libéré ici, sur le fil de la fenêtre, jamais sur le fil audio.
}

void PreviewPlayer::stop()
{
    std::shared_ptr<Voice> old;
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        old = std::exchange (voice, nullptr);
        playing = false;
        playingId = -1;
    }
}

void PreviewPlayer::tick (float pitch)
{
    // Un « blip » de 30 ms : sinus aigu qui descend un peu, attaque douce, chute rapide. −24 dB.
    const auto rate = hostRate.load();
    const auto length = (int) (rate * 0.03);
    auto b = std::make_shared<juce::AudioBuffer<float>> (1, length);
    const auto startHz = 1800.0 + 900.0 * juce::jlimit (0.0f, 1.0f, pitch);
    double phase = 0.0;

    for (int i = 0; i < length; ++i)
    {
        const auto t = i / rate;
        phase += juce::MathConstants<double>::twoPi * startHz * (1.0 - 0.25 * t / 0.03) / rate;
        const auto env = juce::jmin (1.0, t / 0.002) * std::exp (-t / 0.008);
        b->setSample (0, i, (float) (std::sin (phase) * env * 0.063));
    }

    std::shared_ptr<juce::AudioBuffer<float>> old;
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        old = std::exchange (tickSound, b);
        tickPosition = 0;
    }
}

double PreviewPlayer::getPositionSeconds() const
{
    return (double) position.load() / hostRate.load();
}

void PreviewPlayer::render (juce::AudioBuffer<float>& output, int startSample, int numSamples) noexcept
{
    const juce::SpinLock::ScopedTryLockType sl (lock);

    if (! sl.isLocked())
        return;

    if (auto tp = tickPosition.load(); tp >= 0 && tickSound != nullptr)
    {
        const auto n = (int) juce::jmin<juce::int64> (numSamples, tickSound->getNumSamples() - tp);
        for (int ch = 0; ch < output.getNumChannels() && n > 0; ++ch)
            output.addFrom (ch, startSample, *tickSound, 0, (int) tp, n);
        tickPosition = n > 0 && tp + n < tickSound->getNumSamples() ? tp + n : -1;
    }

    if (voice == nullptr || ! playing.load())
        return;

    const auto& data = voice->data;
    auto pos = position.load();
    const auto available = (int) juce::jmin<juce::int64> (numSamples, data.getNumSamples() - pos);

    if (available > 0)
    {
        for (int ch = 0; ch < output.getNumChannels(); ++ch)
            output.addFrom (ch, startSample, data, juce::jmin (ch, data.getNumChannels() - 1), (int) pos, available, 0.8f);

        pos += available;
    }

    position = pos;

    if (pos >= data.getNumSamples())
        playing = false;   // le son reste en mémoire jusqu'au prochain play() ou stop()
}
