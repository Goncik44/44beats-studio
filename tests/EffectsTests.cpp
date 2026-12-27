#include <juce_audio_basics/juce_audio_basics.h>
#include "engine/Engine.h"

struct EffectsTests : juce::UnitTest
{
    EffectsTests() : juce::UnitTest ("Effects") {}

    // 48 kHz at 120 BPM: a step is 6000 samples, a bar 96000.
    template <typename Value>
    static std::shared_ptr<const Sample> make (int length, Value value)
    {
        auto sample = std::make_shared<Sample>();
        sample->sampleRate = 48000.0;
        sample->audio.setSize (1, length);

        for (int i = 0; i < length; ++i)
            sample->audio.setSample (0, i, value (i));

        return sample;
    }

    static std::shared_ptr<const Sample> flat (float level, int length)  { return make (length, [level] (int) { return level; }); }
    static std::shared_ptr<const Sample> click()                         { return make (1, [] (int) { return 0.8f; }); }

    static std::shared_ptr<const Sample> tone (float level, double frequency)
    {
        return make (5 * 48000, [=] (int i) { return level * (float) std::sin (juce::MathConstants<double>::twoPi * frequency * i / 48000.0); });
    }

    static void setUp (Engine& e, int block = 4800)
    {
        e.prepare (48000, block);
        e.setBpm (120);
    }

    static void put (Engine& e, int channel, std::shared_ptr<const Sample> sample, int step = 0)
    {
        e.setSample (channel, std::move (sample));
        e.setVolume (channel, 1.0f);
        e.setStep (0, channel, step, true);
    }

    static juce::AudioBuffer<float> run (Engine& e, int length, int block = 4800)
    {
        juce::AudioBuffer<float> all (2, length);

        for (int at = 0; at < length; at += block)
        {
            juce::AudioBuffer<float> part (all.getArrayOfWritePointers(), 2, at, juce::jmin (block, length - at));
            e.process (part);
        }

        return all;
    }

    static float peak (const juce::AudioBuffer<float>& b, int from, int length)  { return b.getMagnitude (0, from, length); }

    void runTest() override
    {
        beginTest ("with nothing switched on a channel sounds as before");
        {
            Engine e;
            setUp (e);
            put (e, 0, flat (0.8f, 48000));
            e.setPlaying (true);
            const auto out = run (e, 9600);
            expectWithinAbsoluteError (out.getSample (0, 5000), 0.4f, 0.0001f);
            expectWithinAbsoluteError (out.getSample (1, 5000), 0.4f, 0.0001f);
        }

        beginTest ("distortion makes its channel louder and flatter, and no other");
        {
            const auto level = [] (int driven)
            {
                Engine e;
                setUp (e);
                put (e, 0, tone (0.1f, 100.0));
                e.setEffect (driven, Effect::drive, true);
                e.setPlaying (true);
                return peak (run (e, 9600), 4800, 4800);
            };

            expectWithinAbsoluteError (level (1), 0.05f, 0.002f);
            expect (level (0) > 0.12f && level (0) <= 0.31f);
        }

        beginTest ("the filter takes the highs away and leaves the lows");
        {
            const auto level = [] (double frequency, float filter)
            {
                Engine e;
                setUp (e);
                put (e, 0, tone (0.5f, frequency));
                e.setFilter (0, filter);
                e.setPlaying (true);
                return peak (run (e, 9600), 4800, 4800);
            };

            expectWithinAbsoluteError (level (8000.0, 1.0f), 0.217f, 0.01f);   // six samples a wave
            expect (level (8000.0, 0.2f) < 0.02f);
            expect (level (100.0, 0.6f) > 0.23f);
        }

        beginTest ("echo repeats every three steps, quieter each time");
        {
            for (const bool on : { false, true })
            {
                Engine e;
                setUp (e);
                put (e, 0, click());
                e.setEffect (0, Effect::echo, on);
                e.setPlaying (true);
                const auto out = run (e, 48000);
                const float first = peak (out, 17990, 20), second = peak (out, 35990, 20);

                expectWithinAbsoluteError (out.getSample (0, 0), 0.4f, 0.0001f);

                if (on)
                    expect (first > 0.15f && second > 0.04f && second < first);
                else
                    expectEquals (peak (out, 10, 47990), 0.0f);
            }
        }

        beginTest ("reverb leaves a room behind the sound");
        {
            for (const bool on : { false, true })
            {
                Engine e;
                setUp (e);
                put (e, 0, click());
                e.setEffect (0, Effect::reverb, on);
                e.setPlaying (true);
                const auto out = run (e, 24000);

                if (on)
                    expect (peak (out, 5000, 19000) > 0.001f);
                else
                    expectEquals (peak (out, 10, 23990), 0.0f);
            }
        }

        beginTest ("echo rings out after Stop");
        {
            Engine e;
            setUp (e);
            put (e, 0, click());
            e.setEffect (0, Effect::echo, true);
            e.setPlaying (true);
            run (e, 4800);
            e.setPlaying (false);
            expect (peak (run (e, 24000), 13190, 20) > 0.15f);        // 18000 - 4800
        }

        // A kick on the second beat and a long tone that ducks under it.
        const auto pump = [] (Engine& e)
        {
            setUp (e);
            put (e, 0, flat (0.5f, 480), 4);
            put (e, 1, flat (0.2f, 5 * 48000), 0);
            e.setEffect (1, Effect::sidechain, true);
        };

        beginTest ("sidechain ducks a channel under each hit of the source and lets it back");
        {
            Engine e;
            pump (e);
            e.setPlaying (true);
            const auto out = run (e, 72000);
            expectWithinAbsoluteError (out.getSample (0, 23900), 0.1f, 0.001f);
            expect (out.getSample (0, 24720) < 0.04f);
            expect (out.getSample (0, 64000) > 0.095f);
        }

        beginTest ("a muted source ducks nothing, and a source never ducks itself");
        {
            Engine e;
            pump (e);
            e.setMuted (0, true);
            e.setPlaying (true);
            expectWithinAbsoluteError (run (e, 48000).getSample (0, 24720), 0.1f, 0.001f);

            Engine own;
            pump (own);
            own.setEffect (0, Effect::sidechain, true);
            own.setEffect (1, Effect::sidechain, false);
            own.setPlaying (true);
            expectWithinAbsoluteError (run (own, 48000).getSample (0, 24300), 0.35f, 0.001f);
        }

        beginTest ("another channel can be the sidechain source");
        {
            Engine e;
            pump (e);
            e.setSidechainSource (2);
            put (e, 2, click(), 8);
            e.setPlaying (true);
            const auto out = run (e, 72000);
            expectWithinAbsoluteError (out.getSample (0, 24720), 0.1f, 0.001f);
            expect (out.getSample (0, 48720) < 0.04f);
        }

        beginTest ("the limiter keeps peaks under full scale, and can be switched off");
        {
            for (const bool limited : { true, false })
            {
                Engine e;
                setUp (e);

                for (int c = 0; c < 6; ++c)
                    put (e, c, tone (0.9f, 100.0));

                expect (e.getLimiter());
                e.setLimiter (limited);
                e.setPlaying (true);
                const float highest = peak (run (e, 19200), 0, 19200);
                expect (limited ? highest <= 0.971f && highest > 0.9f : highest > 2.5f);
            }
        }

        beginTest ("the master fader turns the whole beat down");
        {
            Engine e;
            setUp (e);
            put (e, 0, flat (0.8f, 48000));
            e.setMasterVolume (0.5f);
            e.setPlaying (true);
            expectWithinAbsoluteError (run (e, 9600).getSample (0, 5000), 0.2f, 0.0001f);
        }

        beginTest ("switching effects while a note sounds makes no jump");
        {
            Engine e;
            setUp (e, 480);
            put (e, 0, tone (0.5f, 200.0));
            put (e, 2, click(), 1);
            e.setVolume (2, 0.001f);                       // still ducks, hardly heard
            e.setSidechainSource (2);
            e.setPlaying (true);
            auto out = run (e, 1000, 480);
            float last = out.getSample (0, 999), biggest = 0.0f;

            const auto listen = [&] (int length)
            {
                const auto part = run (e, length, 480);

                for (int i = 0; i < part.getNumSamples(); ++i)
                {
                    biggest = juce::jmax (biggest, std::abs (part.getSample (0, i) - last));
                    last = part.getSample (0, i);
                }
            };

            for (const bool on : { true, false, true })
            {
                e.setEffect (0, Effect::drive, on);      listen (1013);
                e.setFilter (0, on ? 0.2f : 1.0f);       listen (1013);
                e.setEffect (0, Effect::sidechain, on);  listen (6007);
            }

            expectLessThan (biggest, 0.03f);
        }

        beginTest ("switching the limiter while it holds a loud beat down makes no jump");
        {
            Engine e;
            setUp (e, 480);

            for (int c = 0; c < 6; ++c)
                put (e, c, tone (0.9f, 100.0));

            e.setPlaying (true);
            float last = run (e, 4800, 480).getSample (0, 4799), biggest = 0.0f;

            for (const bool on : { false, true, false })
            {
                e.setLimiter (on);
                const auto part = run (e, 1010, 480);

                for (int i = 0; i < part.getNumSamples(); ++i)
                {
                    biggest = juce::jmax (biggest, std::abs (part.getSample (0, i) - last));
                    last = part.getSample (0, i);
                }
            }

            expectLessThan (biggest, 0.1f);
        }

        beginTest ("clearing a channel switches its effects off");
        {
            Engine e;

            for (const auto effect : { Effect::drive, Effect::reverb, Effect::echo, Effect::sidechain })
                e.setEffect (3, effect, true);

            e.setFilter (3, 0.3f);
            e.clearChannel (3);

            for (const auto effect : { Effect::drive, Effect::reverb, Effect::echo, Effect::sidechain })
                expect (! e.hasEffect (3, effect));

            expectEquals (e.getFilter (3), 1.0f);
        }

        beginTest ("a device block bigger than prepared gives the same sound");
        {
            const auto play = [] (int prepared, int block)
            {
                Engine e;
                setUp (e, prepared);
                put (e, 0, click());
                put (e, 1, tone (0.3f, 300.0), 2);
                e.setEffect (0, Effect::echo, true);
                e.setEffect (1, Effect::reverb, true);
                e.setEffect (1, Effect::sidechain, true);
                e.setPlaying (true);
                return run (e, 48000, block);
            };

            const auto a = play (4800, 4800), b = play (64, 48000);
            float difference = 0.0f;

            for (int i = 0; i < 48000; ++i)
                difference = juce::jmax (difference, std::abs (a.getSample (0, i) - b.getSample (0, i)));

            expectLessThan (difference, 0.0001f);
        }

        beginTest ("with a bar limit nothing new starts afterwards, and held notes still end");
        {
            Engine e;
            setUp (e);
            put (e, 0, click());
            e.setSample (1, flat (0.2f, 5 * 48000));
            e.setNote (0, 1, 15, 0, { 1 });
            e.setBarLimit (2);
            expect (! e.hasFinished());
            e.setPlaying (true);
            const auto out = run (e, 4 * 96000);
            expect (out.getSample (0, 96000) > 0.3f);
            expectEquals (peak (out, 2 * 96000 + 300, 2 * 96000 - 300), 0.0f);
            expect (e.hasFinished());

            Engine song;
            setUp (song);
            put (song, 0, click());
            song.setClip (0, 0, 0);
            song.setSongMode (true);
            song.setBarLimit (1);
            song.setPlaying (true);
            expectEquals (peak (run (song, 3 * 96000), 10, 3 * 96000 - 10), 0.0f);
            expect (song.hasFinished());
        }
    }
};

static EffectsTests effectsTests;
