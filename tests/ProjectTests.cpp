#include <juce_audio_formats/juce_audio_formats.h>
#include "model/Project.h"
#include "model/ProjectActions.h"
#include "model/WavExport.h"
#include "FakeInstrument.h"
#include "ui/ChannelUse.h"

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
                                      broken ("\"clips\": [", "\"clips\": [[0, 500, 0], "),
                                      broken ("\"filter\": 1.0", "\"filter\": 3.0"),
                                      broken ("\"drive\": false", "\"drive\": 7"),
                                      broken ("\"limiter\": true", "\"limiter\": null"),
                                      broken ("\"master\"", "\"glowny\""),
                                      broken ("\"plugin\": \"\"", "\"plugin\": 5"),
                                      broken ("\"plugin\": \"\"", "\"plugin\": \"and a sound too\""),
                                      broken ("\"state\": \"\"", "\"state\": null") })
            {
                expect (readProject (text, other, otherChannels).failed());
                expectEquals (writeProject (other, otherChannels), before);
            }

            const auto newer = readProject (broken ("\"version\": 3", "\"version\": 4"), other, otherChannels);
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

        beginTest ("an ending added to the typed name never replaces another project");
        {
            reset();
            change();
            const auto taken = folder.getChildFile ("somebody.44beats");
            expect (taken.replaceWithText ("somebody's song"));
            toSave = folder.getChildFile ("somebody");
            actions.save();
            expectEquals (taken.loadFileAsString(), juce::String ("somebody's song"));
            expect (session.file() != taken && session.file().existsAsFile());
            expect (session.file().getFileName().endsWith (".44beats"));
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

struct MixerProjectTests : juce::UnitTest
{
    MixerProjectTests() : juce::UnitTest ("Mixer in projects") {}

    static constexpr Effect effects[] = { Effect::drive, Effect::reverb, Effect::echo, Effect::sidechain };

    void runTest() override
    {
        const auto folder = juce::File::createTempFile ("mixer");
        expect (folder.createDirectory().wasOk());

        beginTest ("every mixer setting is saved, opened and counted as a change");
        {
            Engine engine;
            ChannelList channels (engine);
            ProjectSession session (engine, channels);
            session.startNew();

            const auto changes = [&] (auto&& change)
            {
                session.markSaved();
                change();
                expect (session.isDirty());
            };

            for (size_t i = 0; i < 4; ++i)
                changes ([&] { engine.setEffect ((int) i, effects[i], true); });

            changes ([&] { engine.setFilter (4, 0.25f); });
            changes ([&] { engine.setMasterVolume (0.6f); });
            changes ([&] { engine.setLimiter (false); });

            const auto file = folder.getChildFile ("m.44beats");
            expect (session.save (file).wasOk());

            Engine other;
            ChannelList otherChannels (other);
            ProjectSession again (other, otherChannels);
            other.setEffect (0, Effect::reverb, true);
            expect (again.open (file).wasOk());

            for (int c = 0; c < 5; ++c)
                for (const auto effect : effects)
                    expect (other.hasEffect (c, effect) == engine.hasEffect (c, effect));

            expectEquals (other.getFilter (4), 0.25f);
            expectEquals (other.getMasterVolume(), 0.6f);
            expect (! other.getLimiter());

            again.startNew();
            expectEquals (other.getMasterVolume(), 1.0f);
            expect (other.getLimiter() && ! other.hasEffect (1, Effect::reverb) && other.getFilter (4) == 1.0f);
        }

        beginTest ("a project from the previous version opens with the mixer untouched");
        {
            const juce::String old = R"({ "app": "44beats studio", "version": 1, "tempo": 100.0,
                "channels": [ { "slot": 0, "name": "Kick", "colour": "ffff8f5e", "defaultVolume": 80,
                                "namedBySound": false, "sound": "", "volume": 0.5, "muted": false, "cuts": false } ],
                "notes": [ [0, 0, 0, 0, 0, 0] ], "clips": [] })";

            Engine engine;
            ChannelList channels (engine);
            engine.setEffect (0, Effect::drive, true);
            engine.setMasterVolume (0.1f);
            engine.setLimiter (false);
            expect (readProject (old, engine, channels).wasOk());
            expect (engine.getStep (0, 0, 0) && ! engine.hasEffect (0, Effect::drive));
            expectEquals (engine.getFilter (0), 1.0f);
            expectEquals (engine.getMasterVolume(), 1.0f);
            expect (engine.getLimiter());
        }

        beginTest ("the top channel of the rack is the sidechain source");
        {
            Engine engine;
            ChannelList channels (engine);
            expectEquals (engine.getSidechainSource(), 0);
            channels.remove (0);
            expectEquals (engine.getSidechainSource(), channels[0].slot);
            channels.add();
            expectEquals (engine.getSidechainSource(), channels[0].slot);
        }

        // 44.1 kHz at 120 BPM: a bar is 88200 samples.
        const auto click = folder.getChildFile ("click.wav");
        {
            std::unique_ptr<juce::OutputStream> stream = click.createOutputStream();
            auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions()
                                                                              .withSampleRate (44100)
                                                                              .withNumChannels (1)
                                                                              .withBitsPerSample (32));
            juce::AudioBuffer<float> data (1, 1);
            data.setSample (0, 0, 0.8f);
            writer->writeFromAudioSampleBuffer (data, 0, 1);
        }

        const auto load = [] (const juce::File& file)
        {
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
            juce::AudioBuffer<float> audio;

            if (reader != nullptr)
            {
                audio.setSize ((int) reader->numChannels, (int) reader->lengthInSamples);
                reader->read (&audio, 0, (int) reader->lengthInSamples, 0, true, true);
            }

            return audio;
        };
        const auto hits = [] (const juce::AudioBuffer<float>& audio)
        {
            int count = 0;

            for (int i = 0; i < audio.getNumSamples(); ++i)
                if (std::abs (audio.getSample (0, i)) > 0.1f)
                {
                    ++count;
                    i += 1000;                           // one click, however many samples it covers
                }

            return count;
        };
        const auto simple = [&] (Engine& engine, ChannelList& channels)
        {
            channels.setSound (0, click);
            loadSounds (engine, channels);
            engine.setBpm (120);
            engine.setVolume (0, 1.0f);
            engine.setStep (0, 0, 0, true);
        };

        beginTest ("in pattern mode the file holds the pattern four times and then ends");
        {
            Engine engine;
            ChannelList channels (engine);
            simple (engine, channels);
            const auto file = folder.getChildFile ("pat.wav");
            expect (exportWav (engine, channels, file).wasOk());
            const auto audio = load (file);
            expectEquals (audio.getNumChannels(), 2);
            expectEquals (hits (audio), 4);
            expect (audio.getNumSamples() >= 4 * 88200 && audio.getNumSamples() < 6 * 88200);
        }

        beginTest ("in song mode the file holds the song once, with the echo ringing out");
        {
            Engine engine;
            ChannelList channels (engine);
            simple (engine, channels);
            engine.setClip (0, 0, 0);
            engine.setClip (0, 1, 0);
            engine.setSongMode (true);
            engine.setEffect (0, Effect::echo, true);
            const auto file = folder.getChildFile ("song.wav");
            expect (exportWav (engine, channels, file).wasOk());
            const auto audio = load (file);
            expectEquals (hits (audio), 4);                 // two clicks and the first repeat of each
            expect (audio.getNumSamples() >= 2 * 88200 && audio.getNumSamples() < 2 * 88200 + 4 * 44100);
            expect (engine.isSongMode() && ! engine.isPlaying() && engine.getStep (0, 0, 0));
        }

        beginTest ("the file sounds like the program");
        {
            const auto low = writeTone (folder.getChildFile ("low.wav"), 110.0);
            const auto high = writeTone (folder.getChildFile ("high.wav"), 660.0);
            Engine live;
            ChannelList channels (live);
            compose (live, channels, low, high);
            live.setEffect (0, Effect::drive, true);
            live.setEffect (0, Effect::echo, true);
            live.setEffect (channels[1].slot, Effect::sidechain, true);
            live.setEffect (channels[2].slot, Effect::reverb, true);
            live.setFilter (channels[4].slot, 0.4f);
            live.setMasterVolume (0.9f);
            loadSounds (live, channels);

            const auto file = folder.getChildFile ("same.wav");
            expect (exportWav (live, channels, file).wasOk());
            const auto audio = load (file);

            const int bars = juce::roundToInt (2 * 44100 * 240.0 / 93.0);
            juce::AudioBuffer<float> heard (2, bars + 512);
            live.prepare (44100, 512);
            live.setPlaying (true);

            for (int at = 0; at < bars; at += 512)
            {
                juce::AudioBuffer<float> part (heard.getArrayOfWritePointers(), 2, at, 512);
                live.process (part);
            }

            expect (audio.getNumSamples() >= bars);
            float difference = 0.0f;

            for (int side = 0; side < 2; ++side)
                for (int i = 0; i < juce::jmin (bars, audio.getNumSamples()); ++i)
                    difference = juce::jmax (difference, std::abs (audio.getSample (side, i) - heard.getSample (side, i)));

            expect (heard.getMagnitude (0, 0, bars) > 0.05f);
            expectLessThan (difference, 0.00001f);
        }

        beginTest ("nothing to hear: a message and no file");
        {
            Engine engine;
            ChannelList channels (engine);
            const auto file = folder.getChildFile ("empty.wav");
            const auto result = exportWav (engine, channels, file);
            expect (result.failed() && result.getErrorMessage().length() > 5);
            expect (! file.exists());
        }

        beginTest ("a beat turned all the way down is not exported as silence");
        {
            Engine engine;
            ChannelList channels (engine);
            simple (engine, channels);
            engine.setMasterVolume (0.0f);
            const auto file = folder.getChildFile ("silent.wav");
            expect (exportWav (engine, channels, file).failed());
            expect (! file.exists());
        }

        beginTest ("an export that fails leaves the old file as it was");
        {
            Engine engine;
            ChannelList channels (engine);
            simple (engine, channels);
            const auto file = folder.getChildFile ("kept.wav");
            expect (file.replaceWithText ("the old one"));
            expect (file.setReadOnly (true));
            const int filesBefore = folder.getNumberOfChildFiles (juce::File::findFiles);
            const auto result = exportWav (engine, channels, file);
            expect (result.failed() && result.getErrorMessage().contains ("kept.wav"));
            expectEquals (file.loadFileAsString(), juce::String ("the old one"));
            expectEquals (folder.getNumberOfChildFiles (juce::File::findFiles), filesBefore);
            file.setReadOnly (false);
        }

        // A sound made on the spot: a click at each of the given seconds.
        const auto clicks = [] (std::initializer_list<double> seconds, double length)
        {
            auto sample = std::make_shared<Sample>();
            sample->sampleRate = 44100.0;
            sample->audio.setSize (1, (int) (44100 * length));
            sample->audio.clear();

            for (const double at : seconds)
                sample->audio.setSample (0, (int) (44100 * at), 0.8f);

            return std::shared_ptr<const Sample> (sample);
        };

        beginTest ("a sound that goes quiet for a while is not cut off there");
        {
            Engine engine;
            ChannelList channels (engine);
            engine.setSample (0, clicks ({ 0.0, 6.0 }, 7.0));       // two words with a pause
            engine.setBpm (120);
            engine.setVolume (0, 1.0f);
            engine.setStep (0, 0, 0, true);
            engine.setClip (0, 0, 0);
            engine.setSongMode (true);
            const auto file = folder.getChildFile ("pause.wav");
            expect (exportWav (engine, channels, file).wasOk());
            const auto audio = load (file);
            expectEquals (hits (audio), 2);
            expect (audio.getNumSamples() >= 7 * 44100 && audio.getNumSamples() < 9 * 44100);
        }

        beginTest ("a long sound, played an octave down, is exported to its end");
        {
            Engine engine;
            ChannelList channels (engine);
            engine.setSample (0, clicks ({ 0.0, 29.0 }, 30.0));
            engine.setBpm (120);
            engine.setVolume (0, 1.0f);
            engine.setNote (0, 0, 15, -12, {});                     // the last step: 58 s still to go
            const auto file = folder.getChildFile ("long.wav");
            expect (exportWav (engine, channels, file).wasOk());
            const auto audio = load (file);
            expect (audio.getNumSamples() >= 60 * 44100);
            expect (audio.getMagnitude (0, 55 * 44100, audio.getNumSamples() - 55 * 44100) > 0.05f);
        }

        folder.deleteRecursively();
    }
};

static MixerProjectTests mixerProjectTests;

//==============================================================================
struct PluginProjectTests : juce::UnitTest
{
    PluginProjectTests() : juce::UnitTest ("Plugins in projects") {}

    std::vector<std::shared_ptr<FakeInstrument>> made;
    bool pluginsMissing = false;

    PluginMaker maker()
    {
        return [this] (const juce::String&, const juce::MemoryBlock& state, juce::String& error) -> std::shared_ptr<Instrument>
        {
            if (pluginsMissing)
            {
                error = "gone";
                return nullptr;
            }

            made.push_back (std::make_shared<FakeInstrument>());
            made.back()->state = state;
            return made.back();
        };
    }

    void runTest() override
    {
        const auto folder = juce::File::createTempFile ("plugin-projects");
        expect (folder.createDirectory().wasOk());
        const auto file = folder.getChildFile ("p.44beats");

        beginTest ("a plugin and its settings are saved and come back");
        {
            Engine engine;
            ChannelList channels (engine);
            ProjectSession session (engine, channels);
            session.startNew();
            auto synth = std::make_shared<FakeInstrument>();
            channels.setPlugin (4, synth, "description-A", "Synth");
            const int added = channels.add();
            channels.setPlugin (added, std::make_shared<FakeInstrument>(), "description-B", "Synth B");
            expectEquals (channels[4].name, juce::String ("Melodia"));
            expectEquals (channels[added].name, juce::String ("Synth B"));
            expect (engine.getInstrument (channels[4].slot) == synth);
            session.markSaved();

            synth->state = juce::MemoryBlock ("changed", 7);
            expect (session.isDirty());
            expect (session.save (file).wasOk() && ! session.isDirty());

            Engine other;
            ChannelList otherChannels (other);
            ProjectSession again (other, otherChannels);
            again.makePlugin = maker();
            made.clear();
            expect (again.open (file).wasOk());
            expectEquals ((int) made.size(), 2);
            expect (! again.isDirty());
            expectEquals (otherChannels[4].plugin, juce::String ("description-A"));
            const auto opened = std::dynamic_pointer_cast<FakeInstrument> (other.getInstrument (otherChannels[4].slot));
            expect (opened != nullptr && opened->state == juce::MemoryBlock ("changed", 7));

            again.startNew();
            expect (other.getInstrument (4) == nullptr && otherChannels[4].plugin.isEmpty());
        }

        beginTest ("a plugin just loaded has already heard the project's tempo");
        {
            Engine engine;
            ChannelList channels (engine);
            made.clear();
            expect (readProject (file.loadFileAsString().replace ("\"tempo\": 140.0", "\"tempo\": 93.0"),
                                 engine, channels, maker()).wasOk());
            expectEquals (engine.getBpm(), 93.0);

            for (const auto& plugin : made)                     // some keep the tempo with their settings
                expect (plugin->time > 0 && plugin->transport.bpm == 93.0 && plugin->events.empty());

            expectEquals ((int) made.size(), 2);
        }

        beginTest ("a plugin that is not on this computer keeps its settings");
        {
            Engine engine;
            ChannelList channels (engine);
            ProjectSession session (engine, channels);
            session.makePlugin = maker();
            pluginsMissing = true;
            expect (session.open (file).wasOk());
            expect (engine.getInstrument (channels[4].slot) == nullptr);
            expectEquals (channels[4].plugin, juce::String ("description-A"));
            expect (! session.isDirty());
            expect (session.save (file).wasOk());

            pluginsMissing = false;
            Engine other;
            ChannelList otherChannels (other);
            made.clear();
            expect (readProject (file.loadFileAsString(), other, otherChannels, maker()).wasOk());
            expect (! made.empty() && made.front()->state == juce::MemoryBlock ("changed", 7));
        }

        beginTest ("a sound put on a plugin channel replaces the plugin");
        {
            Engine engine;
            ChannelList channels (engine);
            channels.setPlugin (4, std::make_shared<FakeInstrument>(), "description-A", "Synth");
            channels.setSound (4, folder.getChildFile ("x.wav"));
            expect (channels[4].plugin.isEmpty() && channels[4].pluginState.getSize() == 0);
            channels.setPlugin (4, std::make_shared<FakeInstrument>(), "description-A", "Synth");
            expect (channels[4].sound == juce::File());
        }

        const auto load = [] (const juce::File& wav)
        {
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (wav));
            juce::AudioBuffer<float> audio;

            if (reader != nullptr)
            {
                audio.setSize (2, (int) reader->lengthInSamples);
                reader->read (&audio, 0, (int) reader->lengthInSamples, 0, true, true);
            }

            return audio;
        };

        beginTest ("a channel whose plugin is missing still counts as holding one");
        {
            Engine engine;
            ChannelList channels (engine);
            expect (holds (engine, channels[4]) == Holds::nothing);
            channels.setSound (0, folder.getChildFile ("x.wav"));
            expect (holds (engine, channels[0]) == Holds::sound);
            channels.setPlugin (4, std::make_shared<FakeInstrument>(), "description-A", "Synth");
            expect (holds (engine, channels[4]) == Holds::plugin);
            engine.setInstrument (channels[4].slot, nullptr);                   // as when it cannot be loaded
            expect (holds (engine, channels[4]) == Holds::missingPlugin);
        }

        beginTest ("the channels an export leaves out are named");
        {
            Engine engine;
            ChannelList channels (engine);
            expect (leftOutOfExport (engine, channels).isEmpty());
            channels.setPlugin (4, std::make_shared<FakeInstrument>(), "description-A", "Synth");
            expect (leftOutOfExport (engine, channels).isEmpty());
            engine.setInstrument (channels[4].slot, nullptr);
            expectEquals (leftOutOfExport (engine, channels).joinIntoString (","), channels[4].name);
        }

        beginTest ("a plugin that goes quiet for a while is not cut off in the export");
        {
            // Repeats its note a second and a half after letting it go, like a slow delay.
            struct Echoing : FakeInstrument
            {
                juce::int64 released = -1, clock = 0;

                void process (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi, const Transport& now) noexcept override
                {
                    for (const auto metadata : midi)
                        if (metadata.getMessage().isNoteOff())
                            released = clock + metadata.samplePosition;

                    FakeInstrument::process (buffer, midi, now);

                    for (int i = 0; i < buffer.getNumSamples(); ++i)
                        if (released >= 0 && clock + i >= released + 66150 && clock + i < released + 70560)
                            for (int side = 0; side < 2; ++side)
                                buffer.setSample (side, i, 0.1f);

                    clock += buffer.getNumSamples();
                }
            };

            Engine engine;
            ChannelList channels (engine);
            channels.setPlugin (4, std::make_shared<FakeInstrument>(), "description-A", "Synth");
            engine.setStep (0, channels[4].slot, 15, true);
            engine.setBpm (120);
            const auto wav = folder.getChildFile ("echo.wav");
            const PluginMaker echoing = [] (const juce::String&, const juce::MemoryBlock&, juce::String&)
            {
                return std::shared_ptr<Instrument> (std::make_shared<Echoing>());
            };
            expect (exportWav (engine, channels, wav, echoing).wasOk());
            const auto audio = load (wav);

            // Four bars, then the repeat of the last note, then a second of quiet and no more.
            const int repeat = 4 * 88200 + 66150;
            expect (audio.getNumSamples() > repeat + 4000);
            expect (audio.getNumSamples() < repeat + 4410 + 44100 + 1024);
            expect (audio.getNumSamples() > repeat && audio.getMagnitude (repeat, 4000) > 0.02f);
        }

        beginTest ("a project from before plugins opens without any");
        {
            const juce::String old = R"({ "app": "44beats studio", "version": 2, "tempo": 100.0,
                "master": { "volume": 1.0, "limiter": true },
                "channels": [ { "slot": 0, "name": "Kick", "colour": "ffff8f5e", "defaultVolume": 80,
                                "namedBySound": false, "sound": "", "volume": 0.5, "muted": false, "cuts": false,
                                "filter": 1.0, "drive": false, "reverb": false, "echo": false, "sidechain": false } ],
                "notes": [], "clips": [] })";
            Engine engine;
            ChannelList channels (engine);
            made.clear();
            expect (readProject (old, engine, channels, maker()).wasOk());
            expect (channels[0].plugin.isEmpty() && made.empty());
        }

        beginTest ("the export plays a second copy of the plugin, from the first sample");
        {
            Engine engine;
            ChannelList channels (engine);
            auto live = std::make_shared<FakeInstrument>();
            live->state = juce::MemoryBlock ("mine", 4);
            channels.setPlugin (4, live, "description-A", "Synth");
            engine.setStep (0, channels[4].slot, 0, true);
            engine.setBpm (120);
            const auto wav = folder.getChildFile ("synth.wav");
            made.clear();
            expect (exportWav (engine, channels, wav, maker()).wasOk());
            expectEquals ((int) made.size(), 1);

            if (made.size() == 1)
            {
                expect (made[0]->state == juce::MemoryBlock ("mine", 4));
                expect (made[0]->events.size() == 8);                  // the pattern four times
            }

            expect (live->events.empty() && live->time == 0 && engine.getInstrument (channels[4].slot) == live);
            const auto audio = load (wav);
            expect (audio.getNumSamples() > 4 * 88200);
            expectWithinAbsoluteError (audio.getSample (0, 0), 0.0275f, 0.0005f);       // Melodia plays at 55%
        }

        beginTest ("an export that cannot load the plugin says so and writes nothing");
        {
            Engine engine;
            ChannelList channels (engine);
            channels.setPlugin (4, std::make_shared<FakeInstrument>(), "description-A", "Synth");
            engine.setStep (0, channels[4].slot, 0, true);
            const auto wav = folder.getChildFile ("no.wav");
            pluginsMissing = true;

            for (const auto& plugins : { maker(), PluginMaker() })
            {
                const auto result = exportWav (engine, channels, wav, plugins);
                expect (result.failed() && result.getErrorMessage().contains ("Melodia"), result.getErrorMessage());
                expect (! wav.exists());
            }

            pluginsMissing = false;
        }

        folder.deleteRecursively();
    }
};

static PluginProjectTests pluginProjectTests;
