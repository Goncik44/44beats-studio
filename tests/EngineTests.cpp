#include <juce_audio_formats/juce_audio_formats.h>
#include "engine/Engine.h"

namespace
{
    juce::File writeAudio (juce::AudioFormat&& format, const juce::String& extension,
                           double sampleRate, int bits, const juce::AudioBuffer<float>& data)
    {
        const auto file = juce::File::createTempFile (extension);
        std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
        auto writer = format.createWriterFor (stream, juce::AudioFormatWriterOptions()
                                                          .withSampleRate (sampleRate)
                                                          .withNumChannels (1)
                                                          .withBitsPerSample (bits));
        writer->writeFromAudioSampleBuffer (data, 0, data.getNumSamples());
        return file;
    }

    // Writes a mono float WAV. With impulse = true only the first sample is non-zero.
    juce::File writeWav (double sampleRate, int numSamples, float value, bool impulse)
    {
        juce::AudioBuffer<float> data (1, numSamples);
        data.clear();

        for (int i = 0; i < (impulse ? 1 : numSamples); ++i)
            data.setSample (0, i, value);

        return writeAudio (juce::WavAudioFormat(), ".wav", sampleRate, 32, data);
    }

    // Rises from silence over 20 ms and then holds, so starting it does not click.
    std::shared_ptr<const Sample> makeSwell (int numSamples, float value)
    {
        auto sample = std::make_shared<Sample>();
        sample->sampleRate = 48000;
        sample->audio.setSize (1, numSamples);

        for (int i = 0; i < numSamples; ++i)
            sample->audio.setSample (0, i, value * juce::jmin (1.0f, (float) i / 960.0f));

        return sample;
    }

    // The biggest jump between neighbouring samples; a click shows up here.
    float biggestStep (const juce::AudioBuffer<float>& buffer, float& last)
    {
        float biggest = 0.0f;

        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            biggest = juce::jmax (biggest, std::abs (buffer.getSample (0, i) - last));
            last = buffer.getSample (0, i);
        }

        return biggest;
    }

    std::shared_ptr<const Sample> makeSample (double sampleRate, int numSamples, float value, bool impulse)
    {
        const auto file = writeWav (sampleRate, numSamples, value, impulse);
        std::shared_ptr<const Sample> sample;
        const auto result = loadSample (file, sample);
        jassert (result.wasOk());
        file.deleteFile();
        return sample;
    }

    juce::AudioBuffer<float> render (Engine& engine, int numSamples)
    {
        juce::AudioBuffer<float> out (2, numSamples);
        engine.process (out);
        return out;
    }

    int countLouderThan (const juce::AudioBuffer<float>& buffer, float level)
    {
        int count = 0;

        for (int i = 0; i < buffer.getNumSamples(); ++i)
            if (std::abs (buffer.getSample (0, i)) > level)
                ++count;

        return count;
    }
}

struct EngineTests : juce::UnitTest
{
    EngineTests() : juce::UnitTest ("Engine") {}

    void runTest() override
    {
        beginTest ("a stopped engine gives silence");
        {
            Engine e;
            e.prepare (48000, 512);
            e.setSample (makeSample (48000, 1, 0.8f, true));

            juce::AudioBuffer<float> out (2, 512);
            for (int ch = 0; ch < 2; ++ch)
                juce::FloatVectorOperations::fill (out.getWritePointer (ch), 1.0f, 512);   // leftovers

            e.process (out);
            expectEquals (out.getMagnitude (0, 512), 0.0f);
        }

        beginTest ("play hits at sample 0 and again after 24000, on both channels");
        {
            Engine e;
            e.prepare (48000, 24001);
            e.setSample (makeSample (48000, 1, 0.8f, true));
            e.setBpm (120);
            e.setPlaying (true);
            const auto out = render (e, 24001);

            expectWithinAbsoluteError (out.getSample (0, 0), 0.8f, 0.001f);
            expectWithinAbsoluteError (out.getSample (1, 0), 0.8f, 0.001f);
            expectWithinAbsoluteError (out.getSample (0, 24000), 0.8f, 0.001f);
            expectEquals (countLouderThan (out, 0.001f), 2);
        }

        beginTest ("small blocks sound the same as one big block");
        {
            const auto sample = makeSample (48000, 300, 0.5f, false);
            Engine whole, pieces;

            for (auto* e : { &whole, &pieces })
            {
                e->prepare (48000, 24064);
                e->setSample (sample);
                e->setBpm (120);
                e->setPlaying (true);
            }

            const auto a = render (whole, 24064);
            juce::AudioBuffer<float> b (2, 24064);

            for (int start = 0; start < 24064; start += 128)
                b.copyFrom (0, start, render (pieces, 128), 0, 0, 128);

            float difference = 0.0f;
            for (int i = 0; i < 24064; ++i)
                difference = juce::jmax (difference, std::abs (a.getSample (0, i) - b.getSample (0, i)));

            expectEquals (difference, 0.0f);
        }

        beginTest ("a 48 kHz sample keeps its length on a 44.1 kHz card");
        {
            Engine e;
            e.prepare (44100, 22050);
            e.setSample (makeSample (48000, 4800, 0.5f, false));
            e.setBpm (60);
            e.setPlaying (true);
            expectWithinAbsoluteError (countLouderThan (render (e, 22050), 0.25f), 4410, 2);
        }

        beginTest ("changing the device rate resamples from the original file");
        {
            Engine e;
            e.setSample (makeSample (48000, 4800, 0.5f, false));   // before the device is known
            e.prepare (48000, 22050);
            e.prepare (44100, 22050);
            e.setBpm (60);
            e.setPlaying (true);
            expectWithinAbsoluteError (countLouderThan (render (e, 22050), 0.25f), 4410, 2);
        }

        beginTest ("stopping fades out and then stays silent");
        {
            Engine e;
            e.prepare (48000, 512);
            e.setSample (makeSample (48000, 48000, 0.5f, false));
            e.setPlaying (true);
            render (e, 512);
            e.setPlaying (false);

            const auto fade = render (e, 512);
            expect (std::abs (fade.getSample (0, 0)) > 0.4f);
            expect (std::abs (fade.getSample (0, 511)) < 0.01f);
            expectEquals (render (e, 512).getMagnitude (0, 512), 0.0f);
        }

        beginTest ("a broken file is refused and the old sample stays");
        {
            const auto file = juce::File::createTempFile (".wav");
            file.replaceWithText ("this is not audio");
            const auto old = makeSample (48000, 1, 0.8f, true);
            auto sample = old;

            expect (loadSample (file, sample).failed());
            expect (sample == old);
            file.deleteFile();
        }

        beginTest ("a missing file is refused");
        {
            std::shared_ptr<const Sample> sample;
            expect (loadSample (juce::File::createTempFile (".wav"), sample).failed());
        }

        beginTest ("a file longer than 30 seconds is refused");
        {
            const auto file = writeWav (8000, 31 * 8000, 0.1f, false);
            std::shared_ptr<const Sample> sample;
            const auto result = loadSample (file, sample);

            expect (result.failed());
            expect (result.getErrorMessage().contains ("30"));
            expect (sample == nullptr);
            file.deleteFile();
        }

        beginTest ("a file with nothing but silence is refused and the old sample stays");
        {
            const auto file = writeWav (48000, 4800, 0.0f, false);
            const auto old = makeSample (48000, 1, 0.8f, true);
            auto sample = old;

            expect (loadSample (file, sample).failed());
            expect (sample == old);
            file.deleteFile();
        }

        beginTest ("a cut-off FLAC is refused and the old sample stays");
        {
            juce::Random random (44);
            juce::AudioBuffer<float> noise (1, 48000);

            for (int i = 0; i < noise.getNumSamples(); ++i)
                noise.setSample (0, i, random.nextFloat() - 0.5f);

            const auto file = writeAudio (juce::FlacAudioFormat(), ".flac", 48000, 16, noise);
            juce::MemoryBlock bytes;
            file.loadFileAsData (bytes);
            expect (bytes.getSize() > 20000);
            file.replaceWithData (bytes.getData(), 8000);

            const auto old = makeSample (48000, 1, 0.8f, true);
            auto sample = old;

            expect (loadSample (file, sample).failed());
            expect (sample == old);
            file.deleteFile();
        }

        beginTest ("the ninth overlapping hit fades the oldest voice instead of cutting it");
        {
            Engine e;
            e.prepare (48000, 512);
            e.setSample (makeSwell (6 * 48000, 0.1f));   // longer than 8 beats at 200 BPM
            e.setBpm (200);
            e.setPlaying (true);

            float last = 0.0f, step = 0.0f, loudest = 0.0f;

            for (int block = 0; block < 12 * 14400 / 512; ++block)
            {
                const auto out = render (e, 512);
                step = juce::jmax (step, biggestStep (out, last));
                loudest = juce::jmax (loudest, out.getMagnitude (0, 512));
            }

            expectLessThan (step, 0.01f);
            expectLessThan (loudest, 0.91f);             // still only eight voices plus the fading one
            expectWithinAbsoluteError (last, 0.8f, 0.01f);
        }

        beginTest ("loading another sound while playing fades the old one");
        {
            Engine e;
            e.prepare (48000, 512);
            e.setSample (makeSample (48000, 48000, 0.5f, false));
            e.setPlaying (true);
            render (e, 512);
            e.setSample (makeSample (48000, 1, 0.001f, true));

            float last = 0.5f;
            const auto out = render (e, 512);
            expect (out.getSample (0, 0) > 0.4f);
            expectLessThan (biggestStep (out, last), 0.01f);
            expectEquals (render (e, 512).getMagnitude (0, 512), 0.0f);
        }
    }
};

static EngineTests engineTests;
