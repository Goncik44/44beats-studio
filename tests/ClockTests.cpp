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
        Hit h[8];

        beginTest ("120 BPM, 48 kHz: a sixteenth every 6000 samples");
        c.reset();
        expectEquals (c.advance (12001, h, 8), 3);
        expectEquals (h[1].offset, 6000);
        expectEquals (h[2].step, 2);

        beginTest ("small blocks give the same hits");
        c.reset();
        int count = 0;
        for (int i = 0; i < 750; ++i)          // 96000 samples
            count += c.advance (128, h, 8);
        expectEquals (count, 16);

        beginTest ("a tempo change neither doubles nor loses a step");
        c.reset();
        c.advance (3000, h, 8);
        c.setBpm (60);
        expectEquals (c.advance (12000, h, 8), 1);
        expectEquals (h[0].step, 1);

        beginTest ("tempo is clamped");
        c.setBpm (1000);
        c.reset();
        c.advance (1, h, 8);
        expectEquals (c.advance (3600, h, 8), 1);   // 200 BPM = 3600 samples

        beginTest ("steps wrap after sixteen");
        c.setBpm (120);
        c.reset();
        Hit many[20];
        expectEquals (c.advance (6000 * 17, many, 20), 17);
        expectEquals (many[15].step, 15);
        expectEquals (many[16].step, 0);
    }
};

static ClockTests clockTests;
