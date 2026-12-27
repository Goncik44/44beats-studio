#include <juce_audio_formats/juce_audio_formats.h>
#include "model/Project.h"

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

        folder.deleteRecursively();
    }
};

static ProjectTests projectTests;
