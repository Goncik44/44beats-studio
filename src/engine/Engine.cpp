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
    fadeLength = juce::jmax (1, juce::roundToInt (sampleRate * 0.005));
    voices = {};
    publish();
}

void Engine::setSample (std::shared_ptr<const Sample> sample)
{
    const juce::ScopedLock lock (controlLock);
    source = std::move (sample);
    publish();
}

void Engine::publish()
{
    auto next = resample (source, deviceRate);
    std::shared_ptr<const Sample> old;

    {
        const juce::SpinLock::ScopedLockType lock (swapLock);
        old = std::move (pending);
        pending = std::move (next);
        hasPending = true;
    }
}

void Engine::process (juce::AudioBuffer<float>& out) noexcept
{
    out.clear();

    if (swapLock.tryEnter())
    {
        if (hasPending)
        {
            render (out, true);          // the old sound fades out under the new one
            current.swap (pending);
            hasPending = false;
            voices = {};
        }

        swapLock.exit();
    }

    const bool nowPlaying = playing.load();

    if (nowPlaying)
    {
        if (! wasPlaying)
        {
            clock.reset();
            voices = {};
        }

        clock.setBpm (bpm.load());

        Hit hits[64];
        const int count = clock.advance (out.getNumSamples(), hits, 64);

        for (int i = 0; i < count; ++i)
            if (hits[i].step % 4 == 0)
                startVoice (hits[i].offset);

        render (out, false);
    }
    else if (wasPlaying)
    {
        render (out, true);
        voices = {};
    }

    wasPlaying = nowPlaying;
}

void Engine::startVoice (int offset) noexcept
{
    int sounding = 0;
    Voice* oldest = nullptr;
    Voice* chosen = nullptr;

    for (auto& voice : voices)
    {
        if (! voice.active)
        {
            if (chosen == nullptr)
                chosen = &voice;
        }
        else if (voice.fadeLeft < 0)
        {
            ++sounding;

            if (oldest == nullptr || voice.position > oldest->position)
                oldest = &voice;
        }
    }

    // Over the limit: the longest-playing voice fades out instead of being cut.
    if (sounding >= maxSounding)
    {
        oldest->fadeAt = offset;
        oldest->fadeLeft = fadeLength;
    }

    if (chosen == nullptr)
        chosen = oldest;

    *chosen = { 0, offset, true };
}

void Engine::render (juce::AudioBuffer<float>& out, bool fadeOut) noexcept
{
    if (current == nullptr)
        return;

    const auto& audio = current->audio;
    const int blockLength = out.getNumSamples();

    for (auto& voice : voices)
    {
        if (! voice.active)
            continue;

        const bool fading = voice.fadeLeft >= 0;
        const int length = juce::jmin (blockLength - voice.delay, audio.getNumSamples() - voice.position);
        const int full = fading ? juce::jlimit (0, length, voice.fadeAt - voice.delay) : length;
        const int faded = fading ? juce::jmin (length - full, voice.fadeLeft) : 0;

        const float level = fading ? (float) voice.fadeLeft / (float) fadeLength : 1.0f;
        const float endLevel = fading ? (float) (voice.fadeLeft - faded) / (float) fadeLength : 1.0f;

        for (int ch = 0; ch < out.getNumChannels(); ++ch)
        {
            const auto* data = audio.getReadPointer (juce::jmin (ch, audio.getNumChannels() - 1), voice.position);

            if (fadeOut)    // stopping or swapping: the whole block goes down to silence
            {
                out.addFromWithRamp (ch, voice.delay, data, full + faded, level, 0.0f);
                continue;
            }

            out.addFrom (ch, voice.delay, data, full);

            if (faded > 0)
                out.addFromWithRamp (ch, voice.delay + full, data + full, faded, level, endLevel);
        }

        voice.position += full + faded;
        voice.delay = 0;
        voice.active = voice.position < audio.getNumSamples();

        if (fading)
        {
            voice.fadeAt = 0;
            voice.fadeLeft -= faded;
            voice.active = voice.active && voice.fadeLeft > 0;
        }
    }
}
