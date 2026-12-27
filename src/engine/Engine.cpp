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
    if (swapLock.tryEnter())
    {
        if (hasPending)
        {
            current.swap (pending);
            hasPending = false;
            voices = {};
        }

        swapLock.exit();
    }

    out.clear();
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
    // Take a free voice, otherwise the one that has been playing longest.
    auto* chosen = &voices[0];

    for (auto& voice : voices)
    {
        if (! voice.active)
        {
            chosen = &voice;
            break;
        }

        if (voice.position > chosen->position)
            chosen = &voice;
    }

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

        const int length = juce::jmin (blockLength - voice.delay, audio.getNumSamples() - voice.position);

        for (int ch = 0; ch < out.getNumChannels(); ++ch)
        {
            const auto* data = audio.getReadPointer (juce::jmin (ch, audio.getNumChannels() - 1), voice.position);

            if (fadeOut)
                out.addFromWithRamp (ch, voice.delay, data, length, 1.0f, 0.0f);
            else
                out.addFrom (ch, voice.delay, data, length);
        }

        voice.position += length;
        voice.delay = 0;
        voice.active = voice.position < audio.getNumSamples();
    }
}
