#include "Clock.h"
#include <algorithm>
#include <cmath>

void Clock::setBpm (double newBpm) noexcept
{
    bpm = std::clamp (newBpm, 60.0, 200.0);
}

void Clock::reset() noexcept
{
    ticksUntilNext = 0.0;
    nextTick = 0;
}

int Clock::advance (int numSamples, Hit* out, int maxHits) noexcept
{
    const double tick = samplesPerTick();
    double position = ticksUntilNext * tick;
    int count = 0;

    for (;;)
    {
        // A hit landing between two samples starts on the later one.
        const int offset = std::max (0, (int) std::ceil (position - 1.0e-6));

        if (offset >= numSamples)
            break;

        if (count < maxHits)
            out[count++] = { offset, nextTick };

        nextTick = (nextTick + 1) % ticksPerBar;
        position += tick;
    }

    ticksUntilNext = (position - numSamples) / tick;
    return count;
}
