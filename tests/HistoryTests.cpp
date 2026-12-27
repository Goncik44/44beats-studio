#include <juce_core/juce_core.h>
#include "model/History.h"
#include "FakeInstrument.h"

struct HistoryTests : juce::UnitTest
{
    HistoryTests() : juce::UnitTest ("Undo") {}

    static std::shared_ptr<const Sample> someSound()
    {
        auto sample = std::make_shared<Sample>();
        sample->sampleRate = 44100.0;
        sample->audio.setSize (1, 64);
        sample->audio.clear();
        return sample;
    }

    void runTest() override
    {
        beginTest ("notes, playlist, mixer and tempo go back and forth");
        {
            Engine engine;
            ChannelList channels (engine);
            History history (engine, channels);
            expect (! history.canUndo() && ! history.undo() && ! history.redo());

            engine.setNote (1, 0, 3, -2, { 4, NoteType::slide });
            history.commit();
            history.commit();                                   // nothing new, nothing kept
            engine.setClip (2, 7, 1);
            engine.setVolume (3, 0.25f);
            engine.setEffect (3, Effect::echo, true);
            engine.setBpm (93.0);
            history.commit();

            expect (history.undo());
            expect (! engine.getClip (2, 7) && engine.getBpm() == 140.0 && ! engine.hasEffect (3, Effect::echo));
            expect (std::abs (engine.getVolume (3) - 0.75f) < 0.001f);
            expect (engine.getNote (1, 0, 3, -2).has_value());
            expect (history.undo());
            expect (! engine.getNote (1, 0, 3, -2).has_value() && ! history.undo());

            expect (history.redo() && history.redo() && ! history.redo());
            const auto note = engine.getNote (1, 0, 3, -2);
            expect (note.has_value() && note->length == 4 && note->type == NoteType::slide);
            expect (engine.getClip (2, 7) == 1 && engine.getBpm() == 93.0 && engine.hasEffect (3, Effect::echo));
        }

        beginTest ("a new change forgets what was undone");
        {
            Engine engine;
            ChannelList channels (engine);
            History history (engine, channels);
            engine.setStep (0, 0, 0, true);
            history.commit();
            history.undo();
            engine.setStep (0, 0, 5, true);
            history.commit();
            expect (! history.canRedo());
            history.undo();
            expect (! engine.getStep (0, 0, 0) && ! engine.getStep (0, 0, 5));
        }

        beginTest ("a change not yet committed is what undo takes back");
        {
            Engine engine;
            ChannelList channels (engine);
            History history (engine, channels);
            engine.setStep (0, 0, 0, true);
            expect (history.undo() && ! engine.getStep (0, 0, 0));
            expect (history.redo() && engine.getStep (0, 0, 0));
        }

        beginTest ("a removed channel comes back with its sound, plugin and notes");
        {
            Engine engine;
            ChannelList channels (engine);
            const auto sound = someSound();
            const auto synth = std::make_shared<FakeInstrument>();
            engine.setSample (0, sound);
            channels.setSound (0, juce::File ("C:\\x\\kick.wav"));
            channels.setPlugin (4, synth, "description", "Synth");
            engine.setStep (0, 0, 2, true);
            engine.setStep (0, 4, 3, true);
            History history (engine, channels);

            channels.remove (4);
            channels.remove (0);
            history.commit();
            expect (channels.size() == 3 && ! engine.hasSound (0) && ! engine.hasSound (4));

            expect (history.undo());
            expectEquals (channels.size(), 5);
            expectEquals (channels[0].name, juce::String ("Kick"));
            expect (engine.getSample (0) == sound && engine.getInstrument (4) == synth);
            expectEquals (channels[4].plugin, juce::String ("description"));
            expect (engine.getStep (0, 0, 2) && engine.getStep (0, 4, 3));
            expectEquals (engine.getSidechainSource(), 0);

            expect (history.redo() && channels.size() == 3 && ! engine.hasSound (0));
        }

        beginTest ("a sound that finishes loading is not a step, and one still loading is asked for again");
        {
            Engine engine;
            ChannelList channels (engine);
            channels.setSound (0, juce::File ("C:\\x\\kick.wav"));       // named, not yet loaded
            History history (engine, channels);
            engine.setSample (0, someSound());
            history.commit();
            expect (! history.canUndo());

            History early (engine, channels);
            channels.setSound (1, juce::File ("C:\\x\\clap.wav"));
            early.commit();
            channels.remove (1);
            early.commit();
            early.undo();
            expect (early.waitingForSound() == std::vector<int> { 1 });
        }

        beginTest ("only so many steps are kept");
        {
            Engine engine;
            ChannelList channels (engine);
            History history (engine, channels);

            for (int i = 0; i < History::longest + 20; ++i)
            {
                engine.setBpm (60.0 + i);
                history.commit();
            }

            int steps = 0;

            while (history.undo())
                ++steps;

            expectEquals (steps, History::longest);
            history.reset();
            expect (! history.canUndo() && ! history.canRedo());
        }
    }
};

static HistoryTests historyTests;
