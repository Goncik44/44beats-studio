#include <juce_gui_basics/juce_gui_basics.h>
#include "engine/Engine.h"
#include "plugins/Plugins.h"
#include "ui/PluginWindows.h"
#include "model/WavExport.h"
#include "FakeInstrument.h"

struct PluginTests : juce::UnitTest
{
    PluginTests() : juce::UnitTest ("VST3 plugins") {}

    static constexpr double rate = 44100.0;
    static constexpr int block = 512;

    /** Plays one note for half the length, then lets it go; returns everything. */
    static juce::AudioBuffer<float> play (Instrument& instrument, int blocks, int note = 60)
    {
        juce::AudioBuffer<float> all (2, blocks * block);

        for (int i = 0; i < blocks; ++i)
        {
            juce::MidiBuffer midi;

            if (i == 0)
                midi.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), 0);

            if (i == blocks / 2)
                midi.addEvent (juce::MidiMessage::noteOff (1, note), 0);

            juce::AudioBuffer<float> part (all.getArrayOfWritePointers(), 2, i * block, block);
            instrument.process (part, midi, { 120.0, true, 0.0 });
        }

        return all;
    }

    static float firstHalf (const juce::AudioBuffer<float>& audio)
    {
        return audio.getMagnitude (0, audio.getNumSamples() / 2);
    }

    void runTest() override
    {
        const juce::File synthFile (juce::String::fromUTF8 (TEST_SYNTH_PATH));
        const auto folder = juce::File::createTempFile ("plugins");
        folder.createDirectory();
        PluginHost host;
        juce::String error;

        beginTest ("finding lists plugin files by name without loading them");
        {
            expect (folder.getChildFile ("B/Zeta.vst3/Contents").createDirectory().wasOk());
            expect (folder.getChildFile ("B/Zeta.vst3/Contents/inner.vst3").replaceWithText ("x"));
            expect (folder.getChildFile ("alpha.vst3").replaceWithText ("x"));
            expect (folder.getChildFile ("notes.txt").replaceWithText ("x"));
            const auto found = PluginHost::find ({ folder, folder.getChildFile ("none"), folder });
            expectEquals (found.size(), 2);
            expectEquals (found[0].getFileName(), juce::String ("alpha.vst3"));
            expectEquals (found[1].getFileName(), juce::String ("Zeta.vst3"));
        }

        beginTest ("a file that is no plugin gives a message");
        {
            const auto plugin = host.load (folder.getChildFile ("alpha.vst3"), error);
            expect (plugin == nullptr && error.contains ("alpha"));
        }

        beginTest ("an instrument loads, sounds for its note and is silent after it");
        {
            const auto plugin = host.load (synthFile, error);
            expect (plugin != nullptr, error);

            if (plugin != nullptr)
            {
                expectEquals (plugin->name(), juce::String ("44beats test synth"));
                plugin->prepare (rate, block);
                const auto out = play (*plugin, 20);
                expectWithinAbsoluteError (firstHalf (out), 0.25f, 0.01f);
                expectWithinAbsoluteError (out.getSample (1, 0), 0.25f, 0.01f);
                expectLessThan (out.getMagnitude (15 * block, 5 * block), 0.0001f);
            }
        }

        beginTest ("its settings come back in a new instance");
        {
            const auto plugin = host.load (synthFile, error);
            expect (plugin != nullptr, error);

            if (plugin != nullptr)
            {
                plugin->prepare (rate, block);
                plugin->instance().getParameters()[0]->setValueNotifyingHost (0.5f);
                play (*plugin, 4);                               // the change reaches the sound

                const auto copy = host.restore (plugin->description(), plugin->getState(), error);
                expect (copy != nullptr, error);

                if (copy != nullptr)
                {
                    expect (copy->getState() == plugin->getState());
                    copy->prepare (rate, block);
                    expectWithinAbsoluteError (firstHalf (play (*copy, 20)), 0.125f, 0.01f);
                }
            }
        }

        beginTest ("a plugin that is not there any more gives a message with its name");
        {
            const auto plugin = host.load (synthFile, error);
            expect (plugin != nullptr, error);

            if (plugin != nullptr)
            {
                auto moved = plugin->description().replace ("44beats test synth.vst3", "gone.vst3");
                error.clear();
                expect (host.restore (moved, {}, error) == nullptr);
                expect (error.contains ("44beats test synth"), error);
                expect (host.restore ("nonsense", {}, error) == nullptr);
            }
        }

        beginTest ("a plugin moved to another folder is found there, with its settings");
        {
            const auto plugin = host.load (synthFile, error);
            expect (plugin != nullptr, error);

            if (plugin != nullptr)
            {
                plugin->prepare (rate, block);
                plugin->instance().getParameters()[0]->setValueNotifyingHost (0.5f);
                play (*plugin, 4);

                const auto elsewhere = folder.getChildFile ("moved");
                expect (synthFile.copyDirectoryTo (elsewhere.getChildFile (synthFile.getFileName())));
                const auto gone = plugin->description().replace (synthFile.getFullPathName(),
                                                                 "C:\\nowhere\\" + synthFile.getFileName());
                expect (gone != plugin->description());
                expect (PluginHost::samePlugin (gone, plugin->description()));
                const auto otherId = [] (const juce::String& description)
                {
                    const auto xml = juce::parseXML (description);
                    xml->setAttribute ("uniqueId", "1");
                    return xml->toString();
                };
                expect (! PluginHost::samePlugin (gone, otherId (gone)));
                expect (! PluginHost::samePlugin ("nonsense", "nonsense"));

                const auto found = host.restore (gone, plugin->getState(), error, { elsewhere });
                expect (found != nullptr, error);

                if (found != nullptr)
                    expect (found->getState() == plugin->getState());

                // Another plugin that only has the same file name will not do.
                expect (host.restore (otherId (gone), {}, error, { elsewhere }) == nullptr);
            }
        }

        beginTest ("played through the engine on the beat");
        {
            const auto plugin = host.load (synthFile, error);
            expect (plugin != nullptr, error);

            if (plugin != nullptr)
            {
                Engine engine;
                engine.prepare (rate, block);
                engine.setInstrument (0, plugin);
                engine.setVolume (0, 1.0f);
                engine.setStep (0, 0, 0, true);
                engine.setPlaying (true);
                juce::AudioBuffer<float> out (2, 44100);
                engine.process (out);
                expectWithinAbsoluteError (out.getMagnitude (0, 2000), 0.125f, 0.01f);
                expectLessThan (out.getMagnitude (20000, 20000), 0.0001f);
            }
        }

        // The real thing, only when asked: SURGE_XT names the "Surge XT.vst3" to use.
        if (const auto path = juce::SystemStats::getEnvironmentVariable ("SURGE_XT", {}); path.isNotEmpty())
        {
            beginTest ("Surge XT plays, and remembers its sound");
            const auto surge = host.load (juce::File (path), error);
            expect (surge != nullptr, error);

            if (surge != nullptr)
            {
                surge->prepare (rate, block);
                const auto before = surge->getState();
                const auto out = play (*surge, 90);
                expect (firstHalf (out) > 0.01f);
                const auto state = surge->getState();
                logMessage ("Surge state: " + juce::String (state.getSize()) + " bytes, same before playing: "
                            + juce::String ((int) (before == state)) + ", same twice: "
                            + juce::String ((int) (surge->getState() == state)));
                play (*surge, 40);
                expect (surge->getState() == state, "the state changes while nothing is touched");

                const auto start = juce::Time::getMillisecondCounterHiRes();
                for (int i = 0; i < 20; ++i)
                    surge->getState();
                logMessage ("getState takes " + juce::String ((juce::Time::getMillisecondCounterHiRes() - start) / 20.0, 2) + " ms");

                const auto copy = host.restore (surge->description(), state, error);
                expect (copy != nullptr, error);

                if (copy != nullptr)
                {
                    expect (copy->getState() == state, "restored state differs before playing");
                    copy->setOffline();
                    copy->prepare (rate, block);
                    const auto again = play (*copy, 90);
                    expect (copy->getState() == state, "restored state differs after playing");
                    expectWithinAbsoluteError (firstHalf (again), firstHalf (out), 0.3f * firstHalf (out));
                    logMessage ("Surge peak: " + juce::String (firstHalf (out), 3) + " and " + juce::String (firstHalf (again), 3));
                }
            }
        }

        // The stage's "done when": Surge XT plays from the piano roll and remembers its sound.
        if (const auto path = juce::SystemStats::getEnvironmentVariable ("SURGE_XT", {}); path.isNotEmpty())
        {
            beginTest ("Surge XT in a project: piano roll, save, open, export");
            const PluginMaker maker = [&host] (const juce::String& d, const juce::MemoryBlock& s, juce::String& e)
            {
                return std::shared_ptr<Instrument> (host.restore (d, s, e));
            };
            const std::shared_ptr<PluginInstrument> surge = host.load (juce::File (path), error);
            expect (surge != nullptr, error);

            if (surge != nullptr)
            {
                Engine engine;
                ChannelList channels (engine);
                ProjectSession session (engine, channels);
                session.makePlugin = maker;
                engine.prepare (rate, block);
                channels.setPlugin (4, surge, surge->description(), surge->name());
                engine.setNote (0, channels[4].slot, 0, 0, { 4 });
                engine.setNote (0, channels[4].slot, 8, 7, { 4 });

                const auto run = [] (Engine& e, int samples)
                {
                    juce::AudioBuffer<float> out (2, samples);
                    e.process (out);
                    return out.getMagnitude (0, samples);
                };

                // Turn some of its knobs, as its window would.
                const auto& knobs = surge->instance().getParameters();
                run (engine, 4096);
                for (int i = 0; i < juce::jmin (12, knobs.size()); ++i)
                    knobs[i]->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, knobs[i]->getValue() * 0.8f + 0.05f));
                engine.setPlaying (true);
                expect (run (engine, 88200) > 0.005f, "silent from the piano roll");
                engine.setPlaying (false);
                run (engine, 44100);

                const auto state = surge->getState();
                const auto file = folder.getChildFile ("surge.44beats");
                expect (session.save (file).wasOk() && ! session.isDirty());

                Engine other;
                ChannelList otherChannels (other);
                ProjectSession again (other, otherChannels);
                again.makePlugin = maker;
                other.prepare (rate, block);
                expect (again.open (file).wasOk());
                const auto opened = std::dynamic_pointer_cast<PluginInstrument> (other.getInstrument (otherChannels[4].slot));
                expect (opened != nullptr);

                if (opened != nullptr)
                {
                    expect (opened->getState() == state, "the sound it remembers differs");
                    other.setPlaying (true);
                    expect (run (other, 88200) > 0.005f);
                    other.setPlaying (false);
                    run (other, 44100);
                    expect (! again.isDirty(), "marked as changed with nothing changed");

                    const auto wav = folder.getChildFile ("surge.wav");
                    expect (exportWav (other, otherChannels, wav, maker).wasOk());
                    expect (wav.getSize() > 4 * 44100 * 6);
                }
            }
        }

        folder.deleteRecursively();
    }
};

static PluginTests pluginTests;

//==============================================================================
struct PluginWindowTests : juce::UnitTest
{
    PluginWindowTests() : juce::UnitTest ("Plugin windows") {}

    struct Count
    {
        int made = 0, gone = 0, pluginGoneFirst = 0;
    };

    struct Editor : juce::Component
    {
        Editor (Count& c, std::weak_ptr<bool> p) : count (c), plugin (std::move (p))  { setSize (300, 200); ++count.made; }
        ~Editor() override
        {
            ++count.gone;
            count.pluginGoneFirst += plugin.expired() ? 1 : 0;
        }

        Count& count;
        std::weak_ptr<bool> plugin;
    };

    struct WithWindow : FakeInstrument
    {
        explicit WithWindow (Count& c) : count (c) {}
        juce::Component* createEditor() override    { return new Editor (count, alive); }

        Count& count;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);
    };

    void runTest() override
    {
        Count count;
        Engine engine;
        PluginWindows windows (engine, false);

        beginTest ("one window for a channel's plugin, however often it is asked for");
        {
            expect (! windows.open (4, "x"));
            engine.setInstrument (4, std::make_shared<FakeInstrument>());
            expect (! windows.open (4, "no window of its own"));
            engine.setInstrument (4, std::make_shared<WithWindow> (count));
            expect (windows.open (4, "Synth"));
            expect (windows.open (4, "Synth"));
            expectEquals (windows.count(), 1);
            expectEquals (count.made, 1);
        }

        beginTest ("the window closes when its plugin leaves the channel, the window before the plugin");
        {
            windows.sync();
            expectEquals (windows.count(), 1);
            engine.clearChannel (4);
            windows.sync();
            expectEquals (windows.count(), 0);
            expectEquals (count.gone, 1);
            expectEquals (count.pluginGoneFirst, 0);
        }

        beginTest ("closing them all, and a replaced plugin gets a window of its own");
        {
            engine.setInstrument (4, std::make_shared<WithWindow> (count));
            engine.setInstrument (5, std::make_shared<WithWindow> (count));
            expect (windows.open (4, "A") && windows.open (5, "B"));
            engine.setInstrument (4, std::make_shared<WithWindow> (count));
            expect (windows.open (4, "C"));
            expectEquals (windows.count(), 2);
            expectEquals (count.made, 4);
            expectEquals (count.gone, 2);
            windows.closeAll();
            expectEquals (windows.count(), 0);
            expectEquals (count.gone, 4);
            expectEquals (count.pluginGoneFirst, 0);
        }
    }
};

static PluginWindowTests pluginWindowTests;
