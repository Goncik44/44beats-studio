#pragma once
#include <juce_audio_formats/juce_audio_formats.h>

struct Sample
{
    juce::AudioBuffer<float> audio;   // one or two channels
    double sampleRate = 0.0;
};

/** Reads a whole audio file (up to 30 s). On failure `out` is left as it was. */
juce::Result loadSample (const juce::File& file, std::shared_ptr<const Sample>& out);
