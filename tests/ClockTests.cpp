#include <juce_core/juce_core.h>
#include "engine/Clock.h"

struct ClockTests : juce::UnitTest
{
    ClockTests() : juce::UnitTest ("Clock") {}

    void runTest() override
    {
        Clock c;
        c.prepare (48000);
        c.setBpm (120);
        Hit h[256];

        beginTest ("120 BPM, 48 kHz: twelve ticks in every 6000-sample sixteenth");
        c.reset();
        expectEquals (c.advance (12001, h, 256), 25);
        expectEquals (h[1].offset, 500);
        expectEquals (h[12].offset, 6000);
        expectEquals (h[24].tick, 24);
        expectEquals (c.samplesPerTick(), 500.0);

        beginTest ("small blocks give the same ticks");
        c.reset();
        int count = 0;
        for (int i = 0; i < 750; ++i)          // 96000 samples, one bar
            count += c.advance (128, h, 256);
        expectEquals (count, 192);

        beginTest ("a tempo change neither doubles nor loses a tick");
        c.reset();
        c.advance (3100, h, 256);                   // ticks 0..6
        c.setBpm (60);
        expectEquals (c.advance (12000, h, 256), 12);
        expectEquals (h[0].tick, 7);
        expectEquals (h[0].offset, 800);

        beginTest ("tempo is clamped");
        c.setBpm (1000);
        c.reset();
        c.advance (1, h, 256);
        expectEquals (c.advance (3600, h, 256), 12);   // 200 BPM: 3600 samples a step

        beginTest ("ticks wrap after one bar");
        c.setBpm (120);
        c.reset();
        expectEquals (c.advance (6000 * 17, h, 256), 204);
        expectEquals (h[191].tick, 191);
        expectEquals (h[192].tick, 0);
    }
};

static ClockTests clockTests;
