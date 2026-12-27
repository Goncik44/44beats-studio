#include "ChannelPlayer.h"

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
        {
            voice.fadeAt = 0;
            voice.fadeLeft = fadeLength;
        }
}

void ChannelPlayer::start (int offset, bool cutsItself, bool preview) noexcept
{
    const auto fade = [this, offset] (Voice& voice)
    {
        voice.fadeAt = offset;
        voice.fadeLeft = fadeLength;
    };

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
            if (cutsItself)
            {
                fade (voice);
                continue;
            }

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

    *chosen = { 0, offset, true, 0, -1, preview };
}

void ChannelPlayer::render (juce::AudioBuffer<float>& out, float gainFrom, float gainTo, bool fadeOut) noexcept
{
    if (sample == nullptr)
        return;

    const auto& audio = sample->audio;
    const int blockLength = out.getNumSamples();

    if (blockLength <= 0)
        return;

    const auto gainAt = [=] (int i) { return gainFrom + (gainTo - gainFrom) * ((float) i / (float) blockLength); };

    for (auto& voice : voices)
    {
        if (! voice.active)
            continue;

        const bool fading = voice.fadeLeft >= 0;
        const int length = juce::jmax (0, juce::jmin (blockLength - voice.delay, audio.getNumSamples() - voice.position));
        const int full = fading ? juce::jlimit (0, length, voice.fadeAt - voice.delay) : length;
        const int faded = fading ? juce::jmin (length - full, voice.fadeLeft) : 0;

        const float level = fading ? (float) voice.fadeLeft / (float) fadeLength : 1.0f;
        const float endLevel = fading ? (float) (voice.fadeLeft - faded) / (float) fadeLength : 1.0f;

        const int start = voice.delay, middle = start + full, end = middle + faded;

        for (int ch = 0; ch < out.getNumChannels(); ++ch)
        {
            const auto* data = audio.getReadPointer (juce::jmin (ch, audio.getNumChannels() - 1), voice.position);

            if (fadeOut)    // stopping or swapping: the whole block goes down to silence
            {
                out.addFromWithRamp (ch, start, data, full + faded, level * gainAt (start), 0.0f);
                continue;
            }

            if (full > 0)
                out.addFromWithRamp (ch, start, data, full, gainAt (start), gainAt (middle));

            if (faded > 0)
                out.addFromWithRamp (ch, middle, data + full, faded, level * gainAt (middle), endLevel * gainAt (end));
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
