#include "ChannelPlayer.h"
#include <cmath>

namespace
{
    // Four-point interpolation; exactly the stored value on a whole position.
    float read (const float* data, int length, double position) noexcept
    {
        const int i = (int) position;
        const auto t = (float) (position - i);
        const auto at = [data, length] (int k) { return k < 0 ? data[0] : k < length ? data[k] : 0.0f; };

        const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);

        return ((c3 * t + c2) * t + c1) * t + y1;
    }
}

void ChannelPlayer::reset (int fadeSamples) noexcept
{
    fadeLength = juce::jmax (1, fadeSamples);
    voices = {};
}

bool ChannelPlayer::isBusy() const noexcept
{
    for (const auto& voice : voices)
        if (voice.active)
            return true;

    return false;
}

void ChannelPlayer::fadePreviews() noexcept
{
    for (auto& voice : voices)
        if (voice.active && voice.preview && voice.fadeLeft < 0)
            fade (voice);
}

void ChannelPlayer::cut() noexcept
{
    for (auto& voice : voices)
        if (voice.active && voice.fadeLeft < 0)
            fade (voice);
}

void ChannelPlayer::start (double semitones, int gateTicks, bool preview) noexcept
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
        fade (*oldest);

    if (chosen == nullptr)
        chosen = &voices.front();

    *chosen = { 0.0, semitones, 0.0, 0, gateTicks, -1, true, preview };
}

bool ChannelPlayer::slide (double semitones, int gateTicks, int numSamples) noexcept
{
    bool any = false;
    const int samples = juce::jmax (1, numSamples);

    for (auto& voice : voices)
        if (voice.active && voice.fadeLeft < 0 && ! voice.preview)
        {
            voice.slideStep = (semitones - voice.semitones) / samples;
            voice.slideLeft = samples;

            if (voice.gate > 0)
                voice.gate = juce::jmax (voice.gate, gateTicks);

            any = true;
        }

    return any;
}

void ChannelPlayer::hold (int gateTicks) noexcept
{
    for (auto& voice : voices)
        if (voice.active && voice.fadeLeft < 0 && ! voice.preview && voice.gate > 0)
            voice.gate = juce::jmax (voice.gate, gateTicks);
}

void ChannelPlayer::tick() noexcept
{
    for (auto& voice : voices)
        if (voice.active && voice.fadeLeft < 0 && voice.gate > 0 && --voice.gate == 0)
            fade (voice);
}

void ChannelPlayer::render (juce::AudioBuffer<float>& out, int start, int numSamples,
                            float gainFrom, float gainTo) noexcept
{
    if (sample == nullptr || numSamples <= 0)
        return;

    const auto& audio = sample->audio;
    const int length = audio.getNumSamples();
    const int outputs = juce::jmin (2, out.getNumChannels());
    const float gainStep = (gainTo - gainFrom) / (float) numSamples;

    const float* in[2] {};
    float* to[2] {};

    for (int ch = 0; ch < outputs; ++ch)
    {
        in[ch] = audio.getReadPointer (juce::jmin (ch, audio.getNumChannels() - 1));
        to[ch] = out.getWritePointer (ch, start);
    }

    for (auto& voice : voices)
    {
        if (! voice.active)
            continue;

        double rate = std::exp2 (voice.semitones / 12.0);

        for (int i = 0; i < numSamples && voice.position < length && voice.fadeLeft != 0; ++i)
        {
            float level = gainFrom + gainStep * (float) i;

            if (voice.fadeLeft > 0)
                level *= (float) voice.fadeLeft-- / (float) fadeLength;

            for (int ch = 0; ch < outputs; ++ch)
                to[ch][i] += level * read (in[ch], length, voice.position);

            voice.position += rate;

            if (voice.slideLeft > 0)
            {
                voice.semitones += voice.slideStep;
                --voice.slideLeft;
                rate = std::exp2 (voice.semitones / 12.0);
            }
        }

        voice.active = voice.position < length && voice.fadeLeft != 0;
    }
}
