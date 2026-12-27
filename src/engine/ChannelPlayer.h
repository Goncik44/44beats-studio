#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include "SampleLoader.h"

/** The voices of one channel. Audio thread only, apart from reset() while the
    audio is stopped. Never allocates and never frees a sample. */
class ChannelPlayer
{
public:
    void reset (int fadeSamples) noexcept;                 // drops the voices, sets the fade length
    void stopAll() noexcept                                { voices = {}; }
    bool isBusy() const noexcept;

    /** Starts a voice `offset` samples into the current block. With cutsItself the
        voices already sounding fade out there (how an 808 is usually played).
        A preview voice is one started by a click, not by the pattern. */
    void start (int offset, bool cutsItself, bool preview = false) noexcept;
    void fadePreviews() noexcept;                          // from the start of the block

    /** Adds the voices to out, the gain moving from gainFrom to gainTo across the block.
        With fadeOut every voice goes down to silence by the end of the block. */
    void render (juce::AudioBuffer<float>& out, float gainFrom, float gainTo, bool fadeOut) noexcept;

    std::shared_ptr<const Sample> sample;                  // swapped in by the engine

private:
    struct Voice
    {
        int position = 0;      // next sample to play
        int delay = 0;         // samples into the current block before it starts
        bool active = false;
        int fadeAt = 0;        // samples into the current block where its fade starts
        int fadeLeft = -1;     // samples of fade still to play, -1 while at full level
        bool preview = false;
    };

    static constexpr int maxSounding = 8;
    std::array<Voice, 2 * maxSounding> voices {};          // the second half holds voices fading out
    int fadeLength = 1;
};
