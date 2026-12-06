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

double PreviewPlayer::getPositionSeconds() const
{
    return (double) position.load() / hostRate.load();
}

void PreviewPlayer::render (juce::AudioBuffer<float>& output, int startSample, int numSamples) noexcept
{
    const juce::SpinLock::ScopedTryLockType sl (lock);

    if (! sl.isLocked() || voice == nullptr || ! playing.load())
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
