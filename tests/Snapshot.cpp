#include <juce_audio_utils/juce_audio_utils.h>
#include "ui/MainView.h"
#include "ui/Theme.h"
#include "FakeInstrument.h"

/** Set SNAPSHOT_DIR to get pictures of the window without opening one. */
struct SnapshotTool : juce::UnitTest
{
    SnapshotTool() : juce::UnitTest ("Snapshot") {}

    void runTest() override
    {
        const auto folder = juce::SystemStats::getEnvironmentVariable ("SNAPSHOT_DIR", {});

        if (folder.isEmpty())
            return;

        beginTest ("pictures of the window");
        Theme theme;
        juce::LookAndFeel::setDefaultLookAndFeel (&theme);

        {
            MainView view;
            view.waitForBackgroundWork();
            view.openSomeSounds();
            expect (! view.hasUnsavedChanges());                  // a fresh start asks nothing on close
            view.showDemoBeat();
            expect (! view.hasUnsavedChanges());

            const auto picture = [&] (const juce::String& prefix, int width, int height)
            {
                view.setSize (width, height);
                const auto file = juce::File (folder).getChildFile (prefix + "-" + juce::String (width) + ".png");
                file.deleteFile();
                juce::FileOutputStream stream (file);
                const auto image = view.createComponentSnapshot (view.getLocalBounds(), true, 1.0f);
                expect (juce::PNGImageFormat().writeImageToStream (image, stream));
            };

            picture ("window", 1280, 800);                        // with the playlist
            picture ("window", 960, 600);
            view.keyPressed (juce::KeyPress (juce::KeyPress::F7Key));
            picture ("roll", 1280, 800);
            picture ("roll", 960, 600);
            view.keyPressed (juce::KeyPress (juce::KeyPress::F9Key));
            picture ("mixer", 1280, 800);
            picture ("mixer", 960, 600);

            // A plugin channel, with the test synth; its window is not opened.
            view.keyPressed (juce::KeyPress (juce::KeyPress::F5Key));
            const juce::File synth (juce::String::fromUTF8 (TEST_SYNTH_PATH));
            juce::String error;

            // Checked first: a failure inside the view would put a message box on the screen.
            if (PluginHost().load (synth, error) != nullptr)
            {
                view.putPlugin (synth);
                expect (view.hasUnsavedChanges());
                picture ("plugin", 1280, 800);
                picture ("plugin", 960, 600);
            }
            else
            {
                expect (false, error);
            }

            view.showDemoBeat();                                  // saved again, so New asks nothing

            // A project whose plugin is not here: a double click in the browser must not replace it.
            const auto temp = juce::File::createTempFile ("missing");
            temp.createDirectory();
            const auto project = temp.getChildFile ("m.44beats");
            {
                Engine engine;
                ChannelList channels (engine);
                channels.setPlugin (0, std::make_shared<FakeInstrument>(),
                                    R"(<PLUGIN name="Gone" format="VST3" file="C:\nowhere\Gone.vst3" uniqueId="1"/>)", "Gone");
                expect (ProjectSession (engine, channels).save (project).wasOk());
            }
            const auto wav = temp.getChildFile ("hit.wav");
            {
                std::unique_ptr<juce::OutputStream> stream = wav.createOutputStream();
                auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions()
                                                                                  .withSampleRate (44100)
                                                                                  .withNumChannels (1)
                                                                                  .withBitsPerSample (24));
                juce::AudioBuffer<float> data (1, 100);
                data.clear();
                data.setSample (0, 0, 0.00001f);                 // the loader refuses pure silence; -100 dB
                writer->writeFromAudioSampleBuffer (data, 0, 100);
            }
            expect (view.openProject (project));
            view.waitForBackgroundWork();
            expect (! view.hasUnsavedChanges());
            view.chooseSound (wav);
            view.waitForBackgroundWork();
            expect (! view.hasUnsavedChanges(), "a double click threw the missing plugin away");
            picture ("missing", 1280, 800);
            temp.deleteRecursively();

            // Only without unsaved changes, so no question can appear on the screen.
            if (! view.hasUnsavedChanges())
            {
                view.keyPressed (juce::KeyPress ('n', juce::ModifierKeys::commandModifier, 0));
                view.waitForBackgroundWork();
                expect (! view.hasUnsavedChanges());
                picture ("new", 1280, 800);
            }
        }

        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }
};

static SnapshotTool snapshotTool;
