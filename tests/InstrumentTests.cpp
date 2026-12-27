#include "engine/Engine.h"
#include "FakeInstrument.h"

struct InstrumentTests : juce::UnitTest
{
    InstrumentTests() : juce::UnitTest ("Instruments on channels") {}

    // 48 kHz at 120 BPM: a step is 6000 samples, a bar 96000.
    struct Rig
    {
        Engine e;
        std::shared_ptr<FakeInstrument> synth = std::make_shared<FakeInstrument>();

        explicit Rig (int block = 480)
        {
            e.prepare (48000, block);
            e.setBpm (120);
            e.setInstrument (0, synth);
            e.setVolume (0, 1.0f);
        }

        juce::AudioBuffer<float> run (int length, int block = 480)
        {
            juce::AudioBuffer<float> all (2, length);

            for (int at = 0; at < length; at += block)
            {
                juce::AudioBuffer<float> part (all.getArrayOfWritePointers(), 2, at, juce::jmin (block, length - at));
                e.process (part);
            }

            return all;
        }
    };

    static std::shared_ptr<const Sample> click()
    {
        auto sample = std::make_shared<Sample>();
        sample->sampleRate = 48000.0;
        sample->audio.setSize (1, 1);
        sample->audio.setSample (0, 0, 0.8f);
        return sample;
    }

    void runTest() override
    {
        beginTest ("a rack step plays middle C for one step, on the sample");
        {
            Rig r;
            r.e.setStep (0, 0, 4, true);
            r.e.setPlaying (true);
            r.run (96000);
            expectEquals (r.synth->log(), juce::String ("+60@24000 -60@30000"));
            expect (r.synth->transport.playing && r.synth->transport.bpm == 120.0);
            expectWithinAbsoluteError (r.synth->transport.quarters, 3.98, 0.03);
        }

        beginTest ("piano roll notes keep their height and length, also in blocks over the announced size");
        {
            Rig r;
            r.e.setNote (0, 0, 0, 7, { 3 });
            r.e.setNote (0, 0, 8, -12, {});
            r.e.setPlaying (true);
            r.run (96000, 4800);
            expectEquals (r.synth->log(), juce::String ("+67@0 -67@18000 +48@48000 -48@54000"));
        }

        beginTest ("a roll plays the note again and again");
        {
            Rig r;
            r.e.setNote (0, 0, 0, 0, { 1, NoteType::roll3 });
            r.e.setPlaying (true);
            r.run (12000);
            expectEquals (r.synth->log(), juce::String ("+60@0 -60@2000 +60@2000 -60@4000 +60@4000 -60@6000"));
        }

        beginTest ("a slide note plays as an ordinary note");
        {
            Rig r;
            r.e.setNote (0, 0, 0, 0, { 4 });
            r.e.setNote (0, 0, 2, 5, { 2, NoteType::slide });
            r.e.setPlaying (true);
            r.run (48000);
            expectEquals (r.synth->log(), juce::String ("+60@0 +65@12000 -60@24000 -65@24000"));
        }

        beginTest ("a note still held is released before it starts again");
        {
            Rig r;
            r.e.setNote (0, 0, 0, 0, { 8 });
            r.e.setNote (0, 0, 2, 0, { 2 });
            r.e.setPlaying (true);
            r.run (96000);
            expectEquals (r.synth->log(), juce::String ("+60@0 -60@12000 +60@12000 -60@24000"));
        }

        beginTest ("Stop releases what is held");
        {
            Rig r;
            r.e.setNote (0, 0, 0, 0, { 8 });
            r.e.setPlaying (true);
            r.run (9600);
            r.e.setPlaying (false);
            r.run (4800);
            expectEquals (r.synth->log(), juce::String ("+60@0 -60@9600"));
        }

        beginTest ("deleting the note or switching the pattern while it sounds still releases it");
        {
            Rig r;
            r.e.setNote (0, 0, 0, 0, { 4 });
            r.e.setPlaying (true);
            r.run (4800);
            r.e.removeNote (0, 0, 0, 0);
            r.e.setPattern (1);
            r.run (48000);
            expectEquals (r.synth->log(), juce::String ("+60@0 -60@24000"));
        }

        beginTest ("the end of an export releases what is held and starts nothing new");
        {
            Rig r;
            r.e.setNote (0, 0, 15, 0, { 1 });
            r.e.setBarLimit (1);
            r.e.setPlaying (true);
            r.run (4 * 96000);
            expectEquals (r.synth->log(), juce::String ("+60@90000 -60@96000"));
        }

        beginTest ("a note tried out sounds for a moment, one at a time, until Play or Cisza");
        {
            Rig r;
            r.e.audition (0, 3);
            r.run (48000);
            expectEquals (r.synth->log(), juce::String ("+63@0 -63@19200"));

            r.synth->events.clear();
            r.e.audition (0, 0);
            r.run (4800);
            r.e.audition (0, 5);
            r.run (4800);
            r.e.stopPreview();
            r.run (4800);
            expectEquals (r.synth->log(), juce::String ("+60@48000 -60@52800 +65@52800 -65@57600"));

            r.synth->events.clear();
            r.e.audition (0, 0);
            r.run (4800);
            r.e.setPlaying (true);
            r.run (4800);
            expectEquals (r.synth->log(), juce::String ("+60@62400 -60@67200"));
        }

        beginTest ("the fader, mute and effects work on what the instrument plays");
        {
            const auto level = [] (std::function<void (Engine&)> change)
            {
                Rig r;
                r.e.setNote (0, 0, 0, 0, { 16 });
                change (r.e);
                r.e.setPlaying (true);
                return r.run (9600).getSample (0, 9000);
            };

            expectWithinAbsoluteError (level ([] (Engine&) {}), 0.05f, 0.0001f);
            expectWithinAbsoluteError (level ([] (Engine& e) { e.setVolume (0, 0.5f); }), 0.025f, 0.0001f);
            expectEquals (level ([] (Engine& e) { e.setMuted (0, true); }), 0.0f);
            expect (level ([] (Engine& e) { e.setEffect (0, Effect::drive, true); }) > 0.1f);
        }

        beginTest ("sidechain ducks the instrument under the top channel");
        {
            Rig r;
            auto pad = std::make_shared<FakeInstrument>();
            r.e.setInstrument (1, pad);
            r.e.setVolume (1, 1.0f);
            r.e.setSample (0, click());
            r.e.setStep (0, 0, 4, true);
            r.e.setNote (0, 1, 0, 0, { 16 });
            r.e.setEffect (1, Effect::sidechain, true);
            r.e.setPlaying (true);
            const auto out = r.run (48000);
            expectWithinAbsoluteError (out.getSample (0, 23000), 0.05f, 0.001f);
            expectLessThan (out.getSample (0, 24500), 0.025f);
        }

        beginTest ("switching effects while it sounds makes no jump");
        {
            Rig r;
            r.e.setNote (0, 0, 0, 0, { 16 });
            r.e.setPlaying (true);
            float last = r.run (4800).getSample (0, 4799), biggest = 0.0f;

            for (const bool on : { true, false })
            {
                r.e.setEffect (0, Effect::drive, on);
                r.e.setVolume (0, on ? 0.7f : 1.0f);
                const auto part = r.run (4800);

                for (int i = 0; i < part.getNumSamples(); ++i)
                {
                    biggest = juce::jmax (biggest, std::abs (part.getSample (0, i) - last));
                    last = part.getSample (0, i);
                }
            }

            expectLessThan (biggest, 0.01f);
        }

        beginTest ("a channel has a sample or an instrument, and clearing it has neither");
        {
            Rig r;
            expect (r.e.hasSound (0) && ! r.e.hasSample (0) && r.e.getInstrument (0) == r.synth);
            r.e.setSample (0, click());
            expect (r.e.hasSound (0) && r.e.hasSample (0) && r.e.getInstrument (0) == nullptr);
            r.e.setInstrument (0, r.synth);
            expect (r.e.hasSound (0) && ! r.e.hasSample (0));
            expect (! r.e.somethingToHear());
            r.e.setStep (0, 0, 0, true);
            expect (r.e.somethingToHear());
            r.e.clearChannel (0);
            expect (! r.e.hasSound (0) && r.e.getInstrument (0) == nullptr);
        }

        beginTest ("a replaced instrument gets no more notes, and the new one only its own");
        {
            Rig r;
            r.e.setNote (0, 0, 0, 0, { 4 });
            r.e.setPlaying (true);
            r.run (4800);
            auto other = std::make_shared<FakeInstrument>();
            r.e.setInstrument (0, other);
            const auto before = r.synth->log();
            r.run (48000);
            expectEquals (r.synth->log(), before);
            expectEquals (other->log(), juce::String());
        }

        beginTest ("the instrument is prepared for the device, before or after it is put on");
        {
            Engine e;
            auto early = std::make_shared<FakeInstrument>();
            e.setInstrument (1, early);
            expectEquals (early->rate, 0.0);
            e.prepare (44100, 256);
            expectEquals (early->rate, 44100.0);
            expectEquals (early->block, 256);

            auto late = std::make_shared<FakeInstrument>();
            e.setInstrument (2, late);
            expectEquals (late->rate, 44100.0);
            expectEquals (late->block, 256);
        }
    }
};

static InstrumentTests instrumentTests;
