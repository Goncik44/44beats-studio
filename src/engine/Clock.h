#pragma once

/** One tick (a twelfth of a sixteenth note) that starts inside the current audio block. */
struct Hit
{
    int offset;   // samples from the start of the block
    int tick;     // 0..191 within the bar
};

/** Turns tempo and sample rate into sample-accurate tick positions. Twelve ticks to a
    step, so rolls of two, three and four hits land exactly. No JUCE, no allocation. */
class Clock
{
public:
    static constexpr int ticksPerStep = 12;
    static constexpr int ticksPerBar = 16 * ticksPerStep;

    double samplesPerTick() const noexcept          { return sampleRate * 60.0 / bpm / 4.0 / ticksPerStep; }
    void prepare (double newSampleRate) noexcept  { sampleRate = newSampleRate; }
    void setBpm (double newBpm) noexcept;          // clamped to 60..200
    void reset() noexcept;                         // next hit: step 0 at offset 0

    /** Moves forward by numSamples and writes the ticks that start in that span.
        Returns how many were written (never more than maxHits). */
    int advance (int numSamples, Hit* out, int maxHits) noexcept;

private:
    double sampleRate = 44100.0;
    double bpm = 140.0;
    double ticksUntilNext = 0.0;   // kept in ticks, so a tempo change keeps the phase
    int nextTick = 0;
};
