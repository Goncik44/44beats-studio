#include <juce_audio_formats/juce_audio_formats.h>
#include "model/Project.h"
#include "model/ProjectActions.h"

namespace
{
    juce::File writeTone (const juce::File& file, double frequency)
    {
        std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
        auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions()
                                                                          .withSampleRate (48000)
                                                                          .withNumChannels (1)
                                                                          .withBitsPerSample (32));
        juce::AudioBuffer<float> data (1, 24000);

        for (int i = 0; i < data.getNumSamples(); ++i)
            data.setSample (0, i, 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * frequency * i / 48000.0));

        writer->writeFromAudioSampleBuffer (data, 0, data.getNumSamples());
        return file;
    }

    void loadSounds (Engine& engine, const ChannelList& channels)
    {
        for (const auto& strip : channels.strips())
        {
            std::shared_ptr<const Sample> sample;

            if (strip.sound != juce::File() && loadSample (strip.sound, sample).wasOk())
                engine.setSample (strip.slot, sample);
        }
    }

    juce::AudioBuffer<float> playSong (Engine& engine)
    {
        constexpr int block = 4800, blocks = 100;
        juce::AudioBuffer<float> all (2, block * blocks);
        engine.prepare (48000, block);
        engine.setPlaying (true);

        for (int i = 0; i < blocks; ++i)
        {
            juce::AudioBuffer<float> part (all.getArrayOfWritePointers(), 2, i * block, block);
            engine.process (part);
        }

        return all;
    }

    // A project that uses a bit of everything.
    void compose (Engine& engine, ChannelList& channels, const juce::File& low, const juce::File& high)
    {
        channels.remove (1);                                   // no clap
        const int added = channels.add();                      // takes its slot
        channels.setSound (0, low);
        channels.setSound (2, low);                            // 808
        channels.setSound (added, high);

        engine.setBpm (93);
        engine.setVolume (0, 0.33f);
        engine.setMuted (2, true);                             // hi-hat
        engine.setCutsItself (channels[added].slot, true);
        engine.setStep (0, 0, 0, true);
        engine.setStep (0, 0, 9, true);
        engine.setNote (0, 3, 0, -5, { 6 });
        engine.setNote (0, 3, 4, 7, { 3, NoteType::slide });
        engine.setNote (1, channels[added].slot, 2, 12, { 2, NoteType::roll4 });
        engine.setNote (7, 3, 15, -12, { 1, NoteType::roll2 });
        engine.setClip (0, 0, 0);
        engine.setClip (1, 1, 1);
        engine.setClip (4, 1, 7);
        engine.setSongMode (true);
    }
}

struct ProjectTests : juce::UnitTest
{
    ProjectTests() : juce::UnitTest ("Project") {}

    void runTest() override
    {
        const auto folder = juce::File::createTempFile ("project");
        expect (folder.createDirectory().wasOk());
        const auto low = writeTone (folder.getChildFile ("low.wav"), 110.0);
        const auto high = writeTone (folder.getChildFile ("wysoki ton.wav"), 660.0);

        beginTest ("a saved song sounds the same when opened again");
        {
            Engine first, second;
            ChannelList firstChannels (first), secondChannels (second);
            compose (first, firstChannels, low, high);
            loadSounds (first, firstChannels);

            ProjectSession session (first, firstChannels), other (second, secondChannels);
            const auto file = folder.getChildFile ("utwor.44beats");
            expect (session.save (file).wasOk());
            expect (session.file() == file);

            second.setStep (2, 0, 5, true);                    // something to be thrown away
            second.setClip (3, 9, 2);
            expect (other.open (file).wasOk());
            loadSounds (second, secondChannels);

            expectEquals (secondChannels.size(), firstChannels.size());

            for (int i = 0; i < secondChannels.size(); ++i)
            {
                expectEquals (secondChannels[i].name, firstChannels[i].name);
                expectEquals (secondChannels[i].slot, firstChannels[i].slot);
                expect (secondChannels[i].colour == firstChannels[i].colour);
                expect (secondChannels[i].sound == firstChannels[i].sound);
            }

            expect (! second.getStep (2, 0, 5) && ! second.getClip (3, 9).has_value());
            expectEquals (second.getBpm(), 93.0);
            expect (second.isSongMode() && second.isMuted (2));

            const auto a = playSong (first), b = playSong (second);
            float difference = 0.0f;

            for (int i = 0; i < a.getNumSamples(); ++i)
                difference = juce::jmax (difference, std::abs (a.getSample (0, i) - b.getSample (0, i)));

            expect (a.getMagnitude (0, a.getNumSamples()) > 0.05f);
            expectEquals (difference, 0.0f);
            expectEquals (writeProject (second, secondChannels), writeProject (first, firstChannels));
        }

        beginTest ("a damaged or newer file is refused and nothing changes");
        {
            Engine engine;
            ChannelList channels (engine);
            compose (engine, channels, low, high);
            const auto good = writeProject (engine, channels);
            expect (good.contains ("\"version\""));

            const auto broken = [&good] (const juce::String& from, const juce::String& to)
            {
                return good.replaceFirstOccurrenceOf (from, to);
            };

            Engine other;
            ChannelList otherChannels (other);
            other.setStep (0, 0, 3, true);
            const auto before = writeProject (other, otherChannels);

            for (const auto& text : { juce::String(), juce::String ("not a project"), juce::String ("{}"),
                                      juce::String ("[1, 2]"), good.substring (0, good.length() / 2),
                                      broken ("\"slot\": 2", "\"slot\": 0"),          // two channels on one slot
                                      broken ("\"slot\": 2", "\"slot\": 16"),
                                      broken ("\"channels\"", "\"kanaly\""),
                                      broken ("\"notes\": [", "\"notes\": [[9, 0, 0, 0, 0, 0], "),
                                      broken ("\"notes\": [", "\"notes\": [[0, 0, 0], "),
                                      broken ("\"clips\": [", "\"clips\": [[0, 500, 0], ") })
            {
                expect (readProject (text, other, otherChannels).failed());
                expectEquals (writeProject (other, otherChannels), before);
            }

            const auto newer = readProject (broken ("\"version\": 1", "\"version\": 2"), other, otherChannels);
            expect (newer.failed() && newer.getErrorMessage().contains ("nowsz"));
            expectEquals (writeProject (other, otherChannels), before);
        }

        beginTest ("changes are noticed, only looking around is not one");
        {
            Engine engine;
            ChannelList channels (engine);
            ProjectSession session (engine, channels);
            session.startNew();
            expect (! session.isDirty());

            engine.setPattern (3);
            engine.setSongMode (true);
            expect (! session.isDirty());

            engine.setStep (0, 0, 0, true);
            expect (session.isDirty());
            engine.setStep (0, 0, 0, false);
            expect (! session.isDirty());

            engine.setVolume (1, 0.1f);
            expect (session.isDirty());
            session.markSaved();
            engine.setClip (0, 0, 0);
            expect (session.isDirty());
            session.markSaved();
            engine.setBpm (100);
            expect (session.isDirty());
        }

        beginTest ("a new project is empty with the five channels");
        {
            Engine engine;
            ChannelList channels (engine);
            ProjectSession session (engine, channels);
            compose (engine, channels, low, high);
            expect (session.save (folder.getChildFile ("a.44beats")).wasOk());

            session.startNew();
            expect (session.file() == juce::File() && ! session.isDirty());
            expectEquals (channels.size(), 5);
            expectEquals (channels[1].name, juce::String ("Clap"));
            expectEquals (engine.songLength(), 0);
            expectEquals (engine.getBpm(), 140.0);
            expect (! engine.isSongMode() && ! engine.getStep (0, 0, 0) && engine.getCutsItself (3));
            expectWithinAbsoluteError (engine.getVolume (0), 0.8f, 0.001f);
        }

        beginTest ("a sound that has gone keeps its place and path");
        {
            const auto gone = folder.getChildFile ("gone.wav");
            Engine engine;
            ChannelList channels (engine);
            channels.setSound (0, gone);
            ProjectSession session (engine, channels);
            const auto file = folder.getChildFile ("b.44beats");
            expect (session.save (file).wasOk());
            expect (session.open (file).wasOk());
            expect (channels[0].sound == gone);
            expect (session.save (file).wasOk());
            expect (file.loadFileAsString().contains ("gone.wav"));
        }

        beginTest ("a save that fails says so and the project stays unsaved");
        {
            Engine engine;
            ChannelList channels (engine);
            ProjectSession session (engine, channels);
            session.startNew();
            engine.setStep (0, 0, 0, true);

            const auto blocked = folder.getChildFile ("a folder");
            expect (blocked.createDirectory().wasOk());
            expect (session.save (blocked).failed());
            expect (session.isDirty() && session.file() == juce::File());
            expect (session.open (folder.getChildFile ("nothing.44beats")).failed());
            expect (engine.getStep (0, 0, 0));
        }

        beginTest ("a save cut short leaves the last good file alone");
        {
            Engine engine;
            ChannelList channels (engine);
            ProjectSession session (engine, channels);
            session.startNew();
            const auto file = folder.getChildFile ("keep.44beats");
            engine.setStep (0, 0, 0, true);
            expect (session.save (file).wasOk());
            const auto good = file.loadFileAsString();
            engine.setStep (0, 0, 4, true);
            const int filesBefore = folder.getNumberOfChildFiles (juce::File::findFiles);

            // A full disk: part of the text lands and nothing complains.
            session.writeTemporary = [] (const juce::File& f, const juce::String& text)
            {
                return f.replaceWithText (text.substring (0, 100));
            };
            expect (session.save (file).failed());
            expect (file.loadFileAsString() == good);
            expect (session.isDirty());

            session.writeTemporary = [] (const juce::File&, const juce::String&) { return false; };
            expect (session.save (file).failed());
            expect (file.loadFileAsString() == good);
            expectEquals (folder.getNumberOfChildFiles (juce::File::findFiles), filesBefore);
        }

        folder.deleteRecursively();
    }
};

static ProjectTests projectTests;

struct ProjectActionsTests : juce::UnitTest
{
    ProjectActionsTests() : juce::UnitTest ("Project actions") {}

    void runTest() override
    {
        const auto folder = juce::File::createTempFile ("actions");
        expect (folder.createDirectory().wasOk());

        Engine engine;
        ChannelList channels (engine);
        ProjectSession session (engine, channels);

        // The answers the "dialogs" give, and what was asked.
        auto answer = ProjectActions::Answer::cancel;
        juce::File toSave, toOpen;
        int asked = 0, savePicks = 0, openPicks = 0, replaced = 0, quits = 0;
        juce::String problem;
        std::function<void (ProjectActions::Answer)> pending;
        bool holdTheQuestion = false;

        ProjectActions actions (session, {
            [&] (auto reply) { ++asked; if (holdTheQuestion) pending = reply; else reply (answer); },
            [&] (auto reply) { ++openPicks; reply (toOpen); },
            [&] (auto reply) { ++savePicks; reply (toSave); } });
        actions.onReplaced = [&] { ++replaced; };
        actions.onProblem = [&] (const juce::String& text) { problem = text; };
        const auto quit = [&] { actions.close ([&] { ++quits; }); };

        const auto reset = [&]
        {
            session.startNew();
            answer = ProjectActions::Answer::cancel;
            toSave = toOpen = juce::File();
            asked = savePicks = openPicks = replaced = quits = 0;
            problem.clear();
        };
        const auto change = [&] { engine.setStep (0, 0, 0, true); };

        beginTest ("without changes nothing is asked");
        {
            reset();
            actions.startNew();
            quit();
            expectEquals (asked, 0);
            expectEquals (replaced, 1);
            expectEquals (quits, 1);
        }

        beginTest ("cancel keeps everything");
        {
            reset();
            change();
            actions.startNew();
            actions.open();
            quit();
            expectEquals (asked, 3);
            expectEquals (replaced + quits + openPicks + savePicks, 0);
            expect (engine.getStep (0, 0, 0));
        }

        beginTest ("choosing not to save throws the changes away");
        {
            reset();
            change();
            answer = ProjectActions::Answer::discard;
            actions.startNew();
            expectEquals (replaced, 1);
            expect (! engine.getStep (0, 0, 0));
            expectEquals (savePicks, 0);
        }

        beginTest ("choosing to save writes the file first, adding the ending");
        {
            reset();
            change();
            answer = ProjectActions::Answer::save;
            toSave = folder.getChildFile ("mój beat v.2");
            quit();
            const auto written = folder.getChildFile ("mój beat v.2.44beats");
            expect (written.existsAsFile());
            expect (session.file() == written);
            expectEquals (quits, 1);
        }

        beginTest ("when the save is given up or fails, nothing is thrown away");
        {
            reset();
            change();
            answer = ProjectActions::Answer::save;
            actions.startNew();                                   // no file chosen
            quit();
            expectEquals (replaced + quits, 0);
            expect (engine.getStep (0, 0, 0));

            toSave = folder.getChildFile ("taken.44beats");
            expect (toSave.createDirectory().wasOk());
            quit();
            expectEquals (quits, 0);
            expect (problem.isNotEmpty() && session.isDirty());
            expect (! actions.isBusy());
        }

        beginTest ("save asks for a file only the first time");
        {
            reset();
            change();
            toSave = folder.getChildFile ("one.44beats");
            actions.save();
            engine.setStep (0, 0, 4, true);
            actions.save();
            expectEquals (savePicks, 1);
            expect (! session.isDirty());

            toSave = folder.getChildFile ("two.44beats");
            actions.saveAs();
            expectEquals (savePicks, 2);
            expect (session.file() == toSave);
        }

        beginTest ("open asks about changes, then for a file; a bad file changes nothing");
        {
            reset();
            change();
            toSave = folder.getChildFile ("good.44beats");
            actions.save();
            engine.setStep (0, 0, 8, true);

            answer = ProjectActions::Answer::discard;
            actions.open();                                       // no file chosen
            expectEquals (replaced, 0);
            expect (engine.getStep (0, 0, 8));

            toOpen = folder.getChildFile ("bad.44beats");
            expect (toOpen.replaceWithText ("nonsense"));
            actions.open();
            expect (problem.isNotEmpty() && engine.getStep (0, 0, 8));
            expectEquals (replaced, 0);

            toOpen = folder.getChildFile ("good.44beats");
            actions.open();
            expectEquals (replaced, 1);
            expect (engine.getStep (0, 0, 0) && ! engine.getStep (0, 0, 8));
            expect (! session.isDirty());
        }

        beginTest ("while a question is open a second request waits its turn out");
        {
            reset();
            change();
            holdTheQuestion = true;
            actions.startNew();
            actions.open();
            quit();
            expectEquals (asked, 1);
            expect (actions.isBusy());
            pending (ProjectActions::Answer::cancel);
            expect (! actions.isBusy());
            quit();
            expectEquals (asked, 2);
            pending (ProjectActions::Answer::discard);
            expectEquals (quits, 1);
            holdTheQuestion = false;
        }

        folder.deleteRecursively();
    }
};

static ProjectActionsTests projectActionsTests;
