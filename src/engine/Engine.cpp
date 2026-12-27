#include "Engine.h"

namespace
{
    std::shared_ptr<const Sample> resample (const std::shared_ptr<const Sample>& in, double rate)
    {
        if (in == nullptr || rate <= 0.0)
            return nullptr;

        if (juce::approximatelyEqual (in->sampleRate, rate))
            return in;

        const double ratio = in->sampleRate / rate;
        const int channels = in->audio.getNumChannels();
        const int inputLength = in->audio.getNumSamples();
        const int length = juce::jmax (1, juce::roundToInt (inputLength / ratio));

        // The interpolator answers a few samples late; render that much extra and cut it off.
        const int latency = juce::roundToInt (juce::LagrangeInterpolator::getBaseLatency() / ratio);
        const int padding = 16 + (int) std::ceil (ratio * (latency + 2));

        auto out = std::make_shared<Sample>();
        out->sampleRate = rate;
        out->audio.setSize (channels, length);

        juce::AudioBuffer<float> padded (1, inputLength + padding), stretched (1, length + latency);

        for (int ch = 0; ch < channels; ++ch)
        {
            padded.clear();
            padded.copyFrom (0, 0, in->audio, ch, 0, inputLength);

            juce::LagrangeInterpolator interpolator;
            interpolator.process (ratio, padded.getReadPointer (0), stretched.getWritePointer (0),
                                  length + latency, padded.getNumSamples(), 0);

            out->audio.copyFrom (ch, 0, stretched, 0, latency, length);
        }

        return out;
    }
}

void Engine::prepare (double sampleRate, int maxBlock)
{
    juce::ignoreUnused (maxBlock);

    const juce::ScopedLock lock (controlLock);
    deviceRate = sampleRate;
    clock.prepare (sampleRate);
    channels[(size_t) previewSlot].source = nullptr;       // an old preview must not replay

    for (auto& channel : channels)
    {
        channel.player.reset (juce::roundToInt (sampleRate * 0.005));
        publish (channel);
    }
}

void Engine::setSample (int channel, std::shared_ptr<const Sample> sample)
{
    if (! isChannel (channel))
        return;

    const juce::ScopedLock lock (controlLock);
    channels[(size_t) channel].source = std::move (sample);
    publish (channels[(size_t) channel]);
}

bool Engine::hasSample (int channel) const
{
    const juce::ScopedLock lock (controlLock);
    return isChannel (channel) && channels[(size_t) channel].source != nullptr;
}

void Engine::publish (Channel& channel)
{
    auto next = resample (channel.source, deviceRate);
    std::shared_ptr<const Sample> old;

    {
        const juce::SpinLock::ScopedLockType lock (swapLock);
        old = std::move (channel.pending);
        channel.pending = std::move (next);
        channel.hasPending = true;
    }
}

void Engine::preview (std::shared_ptr<const Sample> sample)
{
    const juce::ScopedLock lock (controlLock);
    channels[(size_t) previewSlot].source = std::move (sample);
    publish (channels[(size_t) previewSlot]);
}

void Engine::setStep (int patternIndex, int channel, int step, bool on) noexcept
{
    if (! isStep (patternIndex, channel, step))
        return;

    auto& row = steps[(size_t) patternIndex][(size_t) channel];

    if (on)
        row.fetch_or (1u << step);
    else
        row.fetch_and (~(1u << step));
}

bool Engine::getStep (int patternIndex, int channel, int step) const noexcept
{
    return isStep (patternIndex, channel, step)
        && (steps[(size_t) patternIndex][(size_t) channel].load() & (1u << step)) != 0;
}

void Engine::setPattern (int newPattern) noexcept
{
    if (newPattern >= 0 && newPattern < numPatterns)
        pattern = newPattern;
}

bool Engine::patternIsAudible() const
{
    for (int c = 0; c < numChannels; ++c)
        if (steps[(size_t) pattern.load()][(size_t) c].load() != 0 && hasSample (c))
            return true;

    return false;
}

void Engine::setVolume (int channel, float volume) noexcept
{
    if (isChannel (channel))
        channels[(size_t) channel].volume = juce::jlimit (0.0f, 1.0f, volume);
}

float Engine::getVolume (int channel) const noexcept
{
    return isChannel (channel) ? channels[(size_t) channel].volume.load() : 0.0f;
}

void Engine::setMuted (int channel, bool muted) noexcept
{
    if (isChannel (channel))
        channels[(size_t) channel].muted = muted;
}

bool Engine::isMuted (int channel) const noexcept
{
    return isChannel (channel) && channels[(size_t) channel].muted;
}

void Engine::setCutsItself (int channel, bool cuts) noexcept
{
    if (isChannel (channel))
        channels[(size_t) channel].cutsItself = cuts;
}

void Engine::audition (int channel) noexcept
{
    if (isChannel (channel))
        auditions.fetch_or (1u << channel);
}

void Engine::takeNewSamples (juce::AudioBuffer<float>& out) noexcept
{
    if (! swapLock.tryEnter())
        return;

    for (auto& channel : channels)
    {
        if (! channel.hasPending)
            continue;

        channel.player.render (out, channel.gain, channel.gain, true);   // the old sound fades out
        channel.player.stopAll();
        channel.player.sample.swap (channel.pending);                    // freed later, on the window thread
        channel.hasPending = false;

        if (&channel == &channels[(size_t) previewSlot] && channel.player.sample != nullptr)
        {
            for (auto& other : channels)
                other.player.fadePreviews();

            channel.gain = targetGain (channel);
            channel.player.start (0, false, true);
        }
    }

    swapLock.exit();
}

void Engine::process (juce::AudioBuffer<float>& out) noexcept
{
    out.clear();
    takeNewSamples (out);

    for (auto& channel : channels)
        if (! channel.player.isBusy())
            channel.gain = targetGain (channel);     // nothing sounding, so nothing to smooth

    const bool nowPlaying = playing.load();

    if (! nowPlaying)
    {
        if (wasPlaying)
        {
            for (auto& channel : channels)
            {
                channel.player.render (out, channel.gain, channel.gain, true);
                channel.player.stopAll();
            }
        }

        playingStep = -1;
    }

    const bool starting = nowPlaying && ! wasPlaying;
    const auto requested = auditions.exchange (0);

    // Only one preview at a time; pressing Play or "Cisza" ends it.
    const bool silence = silencePreviews.exchange (false);

    if (requested != 0 || starting || silence)
        for (auto& channel : channels)
            channel.player.fadePreviews();

    for (size_t c = 0; c < channels.size(); ++c)
        if ((requested & (1u << c)) != 0)
            channels[c].player.start (0, channels[c].cutsItself, true);

    if (nowPlaying)
    {
        if (starting)
            clock.reset();

        clock.setBpm (bpm.load());

        Hit hits[64];
        const int count = clock.advance (out.getNumSamples(), hits, 64);
        const auto& rows = steps[(size_t) pattern.load()];

        for (int i = 0; i < count; ++i)
        {
            playingStep = hits[i].step;

            for (size_t c = 0; c < rows.size(); ++c)
                if ((rows[c].load() & (1u << hits[i].step)) != 0)
                    channels[c].player.start (hits[i].offset, channels[c].cutsItself);
        }
    }

    for (size_t c = 0; c < channels.size(); ++c)
    {
        auto& channel = channels[c];
        const float target = targetGain (channel);
        channel.player.render (out, channel.gain, target, false);
        channel.gain = target;
    }

    wasPlaying = nowPlaying;
}
