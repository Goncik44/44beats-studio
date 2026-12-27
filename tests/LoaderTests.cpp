#include <juce_audio_formats/juce_audio_formats.h>
#include "browser/LibraryScan.h"
#include "engine/BackgroundLoader.h"

namespace
{
    juce::File soundFile (float value)
    {
        const auto file = juce::File::createTempFile (".wav");
        std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
        auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions()
                                                                          .withSampleRate (48000)
                                                                          .withNumChannels (1)
                                                                          .withBitsPerSample (32));
        juce::AudioBuffer<float> data (1, 100);

        for (int i = 0; i < 100; ++i)
            data.setSample (0, i, value);

        writer->writeFromAudioSampleBuffer (data, 0, 100);
        return file;
    }

    std::vector<BackgroundLoader::Loaded> waitForAll (BackgroundLoader& loader)
    {
        std::vector<BackgroundLoader::Loaded> all;
        BackgroundLoader::Loaded next;

        for (int tries = 0; tries < 2000 && loader.isBusy(); ++tries)
        {
            while (loader.take (next))
                all.push_back (next);

            juce::Thread::sleep (1);
        }

        return all;
    }
}

struct LoaderTests : juce::UnitTest
{
    LoaderTests() : juce::UnitTest ("Loader") {}

    void runTest() override
    {
        const auto first = soundFile (0.2f), second = soundFile (0.4f);
        const auto missing = juce::File::createTempFile (".wav");

        beginTest ("a file comes back loaded, a bad one comes back with a message");
        {
            BackgroundLoader loader;
            loader.request (2, first);
            loader.request (3, missing);
            const auto all = waitForAll (loader);

            expectEquals ((int) all.size(), 2);

            if (all.size() != 2)
                return;

            expectEquals (all[0].target, 2);
            expect (all[0].result.wasOk() && all[0].sample != nullptr && all[0].file == first);
            expectEquals (all[1].target, 3);
            expect (all[1].result.failed() && all[1].sample == nullptr);
        }

        beginTest ("a cancelled load never arrives");
        {
            BackgroundLoader loader;
            loader.request (3, first);
            loader.cancel (3);
            expectEquals ((int) waitForAll (loader).size(), 0);

            loader.request (3, first);
            juce::Thread::sleep (100);                  // loaded, but not yet taken
            loader.cancel (3);
            loader.request (4, second);
            const auto all = waitForAll (loader);
            expect (all.size() == 1 && all[0].target == 4);
        }

        beginTest ("for one target only the newest request is delivered");
        {
            BackgroundLoader loader;

            for (int i = 0; i < 20; ++i)
                loader.request (-1, first);

            loader.request (-1, second);
            loader.request (0, first);
            const auto all = waitForAll (loader);

            int previews = 0;
            juce::File last;

            for (const auto& item : all)
                if (item.target == -1)
                {
                    ++previews;
                    last = item.file;
                }

            expectEquals (previews, 1);
            expect (last == second);
            expectEquals ((int) all.size(), 2);
        }

        first.deleteFile();
        second.deleteFile();
    }
};

static LoaderTests loaderTests;

struct LibraryScanTests : juce::UnitTest
{
    LibraryScanTests() : juce::UnitTest ("Library scan") {}

    void runTest() override
    {
        const auto folder = juce::File::createTempFile ("scan");
        const auto a = folder.getChildFile ("A"), b = folder.getChildFile ("B");
        expect (a.getChildFile ("one.wav").create().wasOk() && b.getChildFile ("two.wav").create().wasOk());

        beginTest ("the list arrives from the background, and a newer scan wins");
        {
            LibraryScan scan;
            SoundIndex found;
            scan.start ({ a });
            scan.start ({ b });
            int deliveries = 0;

            for (int tries = 0; tries < 2000 && scan.isBusy(); ++tries)
            {
                if (scan.take (found))
                    ++deliveries;

                juce::Thread::sleep (1);
            }

            expectEquals (deliveries, 1);
            expectEquals ((int) found.sounds.size(), 1);
            expectEquals (found.sounds.empty() ? juce::String() : found.sounds[0].name, juce::String ("two"));
            expect (found.roots["B"] == b);
        }

        folder.deleteRecursively();
    }
};

static LibraryScanTests libraryScanTests;
