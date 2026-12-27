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

    constexpr float half = Engine::headroom;     // what a full-volume channel is scaled by

    // Channel 0 at full volume with a hit on every beat.
    void beat (Engine& engine, std::shared_ptr<const Sample> sample)
    {
        engine.setVolume (0, 1.0f);
        engine.setSample (0, std::move (sample));

        for (int step = 0; step < Engine::numSteps; step += 4)
            engine.setStep (0, 0, step, true);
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
            beat (e, makeSample (48000, 1, 0.8f, true));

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
            beat (e, makeSample (48000, 1, 0.8f, true));
            e.setBpm (120);
            e.setPlaying (true);
            const auto out = render (e, 24001);

            expectWithinAbsoluteError (out.getSample (0, 0), 0.8f * half, 0.001f);
            expectWithinAbsoluteError (out.getSample (1, 0), 0.8f * half, 0.001f);
            expectWithinAbsoluteError (out.getSample (0, 24000), 0.8f * half, 0.001f);
            expectEquals (countLouderThan (out, 0.001f), 2);
        }

        beginTest ("small blocks sound the same as one big block");
        {
            const auto sample = makeSample (48000, 300, 0.5f, false);
            Engine whole, pieces;

            for (auto* e : { &whole, &pieces })
            {
                e->prepare (48000, 24064);
                beat (*e, sample);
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

        beginTest ("four channels play their own steps and add up");
        {
            Engine e;
            e.prepare (48000, 24001);
            e.setBpm (120);                              // 6000 samples per step

            for (int ch = 0; ch < 4; ++ch)
            {
                e.setVolume (ch, 1.0f);
                e.setSample (ch, makeSample (48000, 1, 0.1f * (float) (ch + 1), true));
                e.setStep (0, ch, 0, true);
                e.setStep (0, ch, ch, true);
            }

            e.setPlaying (true);
            const auto out = render (e, 24001);

            expectWithinAbsoluteError (out.getSample (0, 0), 1.0f * half, 0.001f);
            expectWithinAbsoluteError (out.getSample (0, 6000), 0.2f * half, 0.001f);
            expectWithinAbsoluteError (out.getSample (0, 12000), 0.3f * half, 0.001f);
            expectWithinAbsoluteError (out.getSample (0, 18000), 0.4f * half, 0.001f);
            expectEquals (countLouderThan (out, 0.001f), 4);
        }

        beginTest ("steps and patterns can change while playing");
        {
            Engine e;
            e.prepare (48000, 6000);
            e.setBpm (120);
            e.setVolume (0, 1.0f);
            e.setSample (0, makeSample (48000, 1, 0.8f, true));
            e.setStep (0, 0, 0, true);
            e.setStep (1, 0, 3, true);
            e.setPlaying (true);

            expect (render (e, 6000).getSample (0, 0) > 0.3f);          // step 0
            e.setStep (0, 0, 1, true);
            expect (render (e, 6000).getSample (0, 0) > 0.3f);          // step 1, added just now
            e.setStep (0, 0, 2, true);
            e.setStep (0, 0, 2, false);
            expectEquals (render (e, 6000).getMagnitude (0, 6000), 0.0f);
            e.setPattern (1);
            expect (render (e, 6000).getSample (0, 0) > 0.3f);          // step 3 of pattern 2
        }

        beginTest ("steps outside the grid are ignored");
        {
            Engine e;
            e.setStep (0, 0, 16, true);
            e.setStep (4, 0, 0, true);
            e.setStep (0, 5, 0, true);
            e.setStep (-1, -1, -1, true);
            expect (! e.getStep (0, 0, 16));
            expect (! e.getStep (4, 0, 0));

            for (int step = 0; step < 16; ++step)
                expect (! e.getStep (0, 0, step));
        }

        beginTest ("mute and volume change the level without a click");
        {
            Engine e;
            e.prepare (48000, 512);
            beat (e, makeSample (48000, 48000, 0.8f, false));
            e.setPlaying (true);
            render (e, 512);

            float last = 0.8f * half;
            e.setVolume (0, 0.5f);
            auto out = render (e, 512);
            expectLessThan (biggestStep (out, last), 0.01f);
            expectWithinAbsoluteError (out.getSample (0, 511), 0.4f * half, 0.01f);

            e.setMuted (0, true);
            out = render (e, 512);
            expectLessThan (biggestStep (out, last), 0.01f);
            expectEquals (render (e, 512).getMagnitude (0, 512), 0.0f);
            expect (e.isMuted (0));
        }

        beginTest ("an audition plays once while stopped");
        {
            Engine e;
            e.prepare (48000, 512);
            e.setVolume (2, 1.0f);
            e.setSample (2, makeSample (48000, 1, 0.8f, true));
            e.audition (2);

            expectWithinAbsoluteError (render (e, 512).getSample (0, 0), 0.8f * half, 0.001f);
            expectEquals (render (e, 512).getMagnitude (0, 512), 0.0f);
        }

        beginTest ("a new preview replaces the previous one instead of piling up");
        {
            Engine e;
            e.prepare (48000, 512);
            e.setVolume (4, 1.0f);
            e.setSample (4, makeSwell (5 * 48000, 0.1f));    // a long melody loop
            float last = 0.0f, step = 0.0f;

            for (int press = 0; press < 8; ++press)
            {
                e.audition (4);

                for (int block = 0; block < 4; ++block)
                    step = juce::jmax (step, biggestStep (render (e, 512), last));
            }

            expectLessThan (render (e, 512).getMagnitude (0, 512), 0.11f * half);
            expectLessThan (step, 0.01f);
        }

        beginTest ("previewing another channel, or pressing Play, ends a long preview");
        {
            Engine e;
            e.prepare (48000, 512);
            e.setSample (4, makeSwell (5 * 48000, 0.1f));
            e.setSample (0, makeSample (48000, 1, 0.8f, true));

            e.audition (4);
            render (e, 2048);
            e.audition (0);
            render (e, 512);
            expectEquals (render (e, 512).getMagnitude (0, 512), 0.0f);

            e.audition (4);
            render (e, 2048);
            e.setPlaying (true);                             // the pattern is empty
            render (e, 512);
            expectEquals (render (e, 512).getMagnitude (0, 512), 0.0f);
        }

        beginTest ("a preview during playback leaves the beat ringing");
        {
            Engine e;
            e.prepare (48000, 2048);
            beat (e, makeSwell (5 * 48000, 0.1f));
            e.setPlaying (true);
            render (e, 2048);
            e.audition (0);
            render (e, 2048);
            expectWithinAbsoluteError (render (e, 2048).getMagnitude (0, 2048), 0.2f * half, 0.005f);
        }

        beginTest ("a pattern is audible only with a step on a channel that has a sound");
        {
            Engine e;
            expect (! e.patternIsAudible());
            e.setStep (0, 4, 0, true);                       // Melodia has no sound
            expect (! e.patternIsAudible());
            e.setSample (0, makeSample (48000, 1, 0.8f, true));
            expect (! e.patternIsAudible());
            e.setStep (1, 0, 0, true);                       // another pattern
            expect (! e.patternIsAudible());
            e.setStep (0, 0, 8, true);
            expect (e.patternIsAudible());
        }

        beginTest ("a browser preview plays once, and a newer one replaces it");
        {
            Engine e;
            e.prepare (48000, 512);
            e.preview (makeSwell (5 * 48000, 0.2f));
            render (e, 2048);
            expect (render (e, 512).getMagnitude (0, 512) > 0.05f * half);

            float last = 0.2f * 0.8f * half, step = 0.0f;
            e.preview (makeSample (48000, 1, 0.5f, true));
            step = biggestStep (render (e, 512), last);
            expectLessThan (step, 0.3f);                    // the new hit, not a cut of the old one
            expectEquals (render (e, 512).getMagnitude (0, 512), 0.0f);
        }

        beginTest ("a preview can be stopped, and Play or a channel preview ends it");
        {
            Engine e;
            e.prepare (48000, 512);
            const auto loop = makeSwell (5 * 48000, 0.2f);
            e.setSample (0, makeSample (48000, 1, 0.5f, true));

            const auto silentAfter = [&] (auto&& action)
            {
                e.setPlaying (false);
                render (e, 512);
                e.preview (loop);
                render (e, 2048);
                action();
                render (e, 512);
                return render (e, 512).getMagnitude (0, 512) == 0.0f;
            };

            expect (silentAfter ([&] { e.stopPreview(); }));
            expect (silentAfter ([&] { e.setPlaying (true); }));      // the pattern is empty
            expect (silentAfter ([&] { e.audition (0); }));
        }

        beginTest ("a preview does not touch the channels, and does not replay on a new sound card");
        {
            Engine e;
            e.prepare (48000, 512);
            e.preview (makeSwell (5 * 48000, 0.2f));

            for (int channel = 0; channel < Engine::numChannels; ++channel)
                expect (! e.hasSample (channel));

            expect (! e.patternIsAudible());
            render (e, 2048);
            e.prepare (44100, 512);
            render (e, 512);
            expectEquals (render (e, 512).getMagnitude (0, 512), 0.0f);
        }

        beginTest ("stopping previews also silences a sound just tried on a channel, not the beat");
        {
            Engine e;
            e.prepare (48000, 512);
            e.setSample (4, makeSwell (5 * 48000, 0.2f));
            e.audition (4);
            render (e, 2048);
            e.stopPreview();
            render (e, 512);
            expectEquals (render (e, 512).getMagnitude (0, 512), 0.0f);

            beat (e, makeSwell (5 * 48000, 0.1f));
            e.setPlaying (true);
            render (e, 2048);
            e.stopPreview();
            render (e, 512);
            expectWithinAbsoluteError (render (e, 512).getMagnitude (0, 512), 0.1f * half, 0.005f);
        }

        beginTest ("the playing step is reported, and -1 when stopped");
        {
            Engine e;
            e.prepare (48000, 6000);
            e.setBpm (120);
            expectEquals (e.getPlayingStep(), -1);
            e.setPlaying (true);
            render (e, 6000);
            expectEquals (e.getPlayingStep(), 0);
            render (e, 6000);
            expectEquals (e.getPlayingStep(), 1);
            e.setPlaying (false);
            render (e, 6000);
            expectEquals (e.getPlayingStep(), -1);
        }

        beginTest ("a channel that cuts itself does not pile up");
        {
            Engine e;
            e.prepare (48000, 12000);
            e.setBpm (120);
            beat (e, makeSwell (48000, 0.4f));
            e.setStep (0, 0, 1, true);
            e.setCutsItself (0, true);
            e.setPlaying (true);

            float last = 0.0f;
            const auto out = render (e, 12000);
            expectLessThan (biggestStep (out, last), 0.01f);
            expectLessThan (out.getMagnitude (0, 12000), 0.41f * half);
        }

        beginTest ("a 48 kHz sample keeps its length on a 44.1 kHz card");
        {
            Engine e;
            e.prepare (44100, 22050);
            beat (e, makeSample (48000, 4800, 0.8f, false));
            e.setBpm (60);
            e.setPlaying (true);
            expectWithinAbsoluteError (countLouderThan (render (e, 22050), 0.2f), 4410, 2);
        }

        beginTest ("changing the device rate resamples from the original file");
        {
            Engine e;
            beat (e, makeSample (48000, 4800, 0.8f, false));   // before the device is known
            e.prepare (48000, 22050);
            e.prepare (44100, 22050);
            e.setBpm (60);
            e.setPlaying (true);
            expectWithinAbsoluteError (countLouderThan (render (e, 22050), 0.2f), 4410, 2);
        }

        beginTest ("stopping fades out and then stays silent");
        {
            Engine e;
            e.prepare (48000, 512);
            beat (e, makeSample (48000, 48000, 0.5f, false));
            e.setPlaying (true);
            render (e, 512);
            e.setPlaying (false);

            const auto fade = render (e, 512);
            expect (std::abs (fade.getSample (0, 0)) > 0.4f * half);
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
            beat (e, makeSwell (6 * 48000, 0.1f));   // longer than 8 beats at 200 BPM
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
            expectLessThan (loudest, 0.91f * half);      // still only eight voices plus the fading one
            expectWithinAbsoluteError (last, 0.8f * half, 0.01f);
        }

        beginTest ("loading another sound while playing fades the old one");
        {
            Engine e;
            e.prepare (48000, 512);
            beat (e, makeSample (48000, 48000, 0.5f, false));
            e.setPlaying (true);
            render (e, 512);
            e.setSample (0, makeSample (48000, 1, 0.001f, true));

            float last = 0.5f * half;
            const auto out = render (e, 512);
            expect (out.getSample (0, 0) > 0.4f * half);
            expectLessThan (biggestStep (out, last), 0.01f);
            expectEquals (render (e, 512).getMagnitude (0, 512), 0.0f);
        }
    }
};

static EngineTests engineTests;
