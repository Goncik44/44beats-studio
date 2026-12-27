#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include "SampleLoader.h"

/** The voices of one channel. Audio thread only, apart from reset() while the
    audio is stopped. Never allocates and never frees a sample. Everything happens
    "now": the engine renders up to the moment of an event, then applies it. */
class ChannelPlayer
{
public:
    void reset (int fadeSamples) noexcept;                 // drops the voices, sets the fade length
    void stopAll() noexcept                                { voices = {}; }
    bool isBusy() const noexcept;

    /** Starts a voice `semitones` away from the sound's own pitch. With gateTicks it
        fades out after that many calls of tick(); 0 lets the whole sound play.
        A preview voice is one started by a click, not by the pattern. */
    void start (double semitones, int gateTicks, bool preview = false) noexcept;
    void cut() noexcept;                                   // everything sounding fades out

    /** Bends the sounding notes to the new pitch over numSamples, keeping them going
        for at least gateTicks. False when there is nothing to bend. */
    bool slide (double semitones, int gateTicks, int numSamples) noexcept;

    void hold (int gateTicks) noexcept;                    // notes about to end go on this long
    void tick() noexcept;                                  // one clock tick has passed
    void fadePreviews() noexcept;

    /** Adds numSamples of the voices to out from `start`, the gain moving from
        gainFrom towards gainTo across them. */
    void render (juce::AudioBuffer<float>& out, int start, int numSamples, float gainFrom, float gainTo) noexcept;

    std::shared_ptr<const Sample> sample;                  // swapped in by the engine

private:
    struct Voice
    {
        double position = 0.0;       // in samples of the sound
        double semitones = 0.0;
        double slideStep = 0.0;      // semitones per output sample
        int slideLeft = 0;           // output samples of slide still to go
        int gate = 0;                // ticks until it stops, 0 = never
        int fadeLeft = -1;           // samples of fade still to play, -1 while at full level
        bool active = false;
        bool preview = false;
    };

    void fade (Voice& voice) const noexcept                { voice.fadeLeft = fadeLength; }

    static constexpr int maxSounding = 8;
    std::array<Voice, 2 * maxSounding> voices {};          // the second half holds voices fading out
    int fadeLength = 1;
};
