#pragma once

/** One sixteenth-note step that starts inside the current audio block. */
struct Hit
{
    int offset;   // samples from the start of the block
    int step;     // 0..15
};

/** Turns tempo and sample rate into sample-accurate step positions. No JUCE, no allocation. */
class Clock
{
public:
    void prepare (double newSampleRate) noexcept  { sampleRate = newSampleRate; }
    void setBpm (double newBpm) noexcept;          // clamped to 60..200
    void reset() noexcept;                         // next hit: step 0 at offset 0

    /** Moves forward by numSamples and writes the steps that start in that span.
        Returns how many were written (never more than maxHits). */
    int advance (int numSamples, Hit* out, int maxHits) noexcept;

private:
    double sampleRate = 44100.0;
    double bpm = 140.0;
    double stepsUntilNext = 0.0;   // kept in steps, so a tempo change keeps the phase
    int nextStep = 0;
};
