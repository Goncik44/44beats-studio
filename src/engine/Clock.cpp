#include "Clock.h"
#include <algorithm>
#include <cmath>

void Clock::setBpm (double newBpm) noexcept
{
    bpm = std::clamp (newBpm, 60.0, 200.0);
}

void Clock::reset() noexcept
{
    stepsUntilNext = 0.0;
    nextStep = 0;
}

int Clock::advance (int numSamples, Hit* out, int maxHits) noexcept
{
    const double samplesPerStep = sampleRate * 60.0 / bpm / 4.0;
    double position = stepsUntilNext * samplesPerStep;
    int count = 0;

    for (;;)
    {
        // A hit landing between two samples starts on the later one.
        const int offset = std::max (0, (int) std::ceil (position - 1.0e-6));

        if (offset >= numSamples)
            break;

        if (count < maxHits)
            out[count++] = { offset, nextStep };

        nextStep = (nextStep + 1) % 16;
        position += samplesPerStep;
    }

    stepsUntilNext = (position - numSamples) / samplesPerStep;
    return count;
}
