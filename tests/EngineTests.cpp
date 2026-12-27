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

    // Climbs steadily, so the output tells where in the sample the voice is.
    std::shared_ptr<const Sample> makeRamp (int numSamples)
    {
        auto sample = std::make_shared<Sample>();
        sample->sampleRate = 48000;
        sample->audio.setSize (1, numSamples);

        for (int i = 0; i < numSamples; ++i)
            sample->audio.setSample (0, i, (float) i / (float) numSamples);

        return sample;
    }

    std::shared_ptr<const Sample> makeSine (double frequency, int numSamples, float value)
    {
        auto sample = std::make_shared<Sample>();
        sample->sampleRate = 48000;
        sample->audio.setSize (1, numSamples);

        for (int i = 0; i < numSamples; ++i)
            sample->audio.setSample (0, i, value * juce::jmin (1.0f, (float) i / 960.0f)
                                            * (float) std::sin (juce::MathConstants<double>::twoPi * frequency * i / 48000.0));

        return sample;
    }

    int zeroCrossings (const juce::AudioBuffer<float>& buffer, int from, int to)
    {
        int count = 0;

        for (int i = from + 1; i < to; ++i)
            if ((buffer.getSample (0, i - 1) < 0.0f) != (buffer.getSample (0, i) < 0.0f))
                ++count;

        return count;
    }

    // A channel at full volume, 120 BPM (6000 samples a step), one long block.
    struct Bench
    {
        Bench (std::shared_ptr<const Sample> sample)
        {
            engine.prepare (48000, 96000);
            engine.setBpm (120);
            engine.setVolume (0, 1.0f);
            engine.setSample (0, std::move (sample));
        }

        juce::AudioBuffer<float> play (int numSamples)
        {
            engine.setPlaying (true);
            juce::AudioBuffer<float> out (2, numSamples);
            engine.process (out);
            return out;
        }

        Engine engine;
    };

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
            e.setStep (Engine::numPatterns, 0, 0, true);
            e.setStep (0, Engine::maxChannels, 0, true);
            e.setStep (-1, -1, -1, true);
            expect (! e.getStep (0, 0, 16));
            expect (! e.getStep (Engine::numPatterns, 0, 0));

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
            expect (! e.somethingToHear());
            e.setStep (0, 4, 0, true);                       // Melodia has no sound
            expect (! e.somethingToHear());
            e.setSample (0, makeSample (48000, 1, 0.8f, true));
            expect (! e.somethingToHear());
            e.setStep (1, 0, 0, true);                       // another pattern
            expect (! e.somethingToHear());
            e.setStep (0, 0, 8, true);
            expect (e.somethingToHear());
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

            for (int channel = 0; channel < Engine::maxChannels; ++channel)
                expect (! e.hasSample (channel));

            expect (! e.somethingToHear());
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

        beginTest ("a note an octave up plays twice as fast, an octave down half as fast");
        {
            Bench up (makeRamp (48000)), down (makeRamp (48000));
            up.engine.setNote (0, 0, 0, 12, {});
            down.engine.setNote (0, 0, 0, -12, {});

            expectWithinAbsoluteError (up.play (4000).getSample (0, 1000), 2000.0f / 48000.0f * half, 0.0001f);
            expectWithinAbsoluteError (down.play (4000).getSample (0, 1000), 500.0f / 48000.0f * half, 0.0001f);
        }

        beginTest ("a note with a length stops there, one without rings on");
        {
            const auto sample = makeSwell (5 * 48000, 0.2f);
            Bench ring (sample), one (sample), three (sample);
            ring.engine.setNote (0, 0, 0, 0, {});
            one.engine.setNote (0, 0, 0, 0, { 1 });
            three.engine.setNote (0, 0, 0, 0, { 3 });

            expect (ring.play (30000).getMagnitude (24000, 6000) > 0.05f);

            const auto a = one.play (30000);
            expect (a.getMagnitude (3000, 2900) > 0.05f);
            expectEquals (a.getMagnitude (6300, 23700), 0.0f);

            const auto b = three.play (30000);
            expect (b.getMagnitude (15000, 2900) > 0.05f);
            expectEquals (b.getMagnitude (18300, 11700), 0.0f);
        }

        beginTest ("rolls hit two, three or four times a step, for as long as the note");
        {
            const auto hits = [this] (NoteType type, int length)
            {
                Bench bench (makeSample (48000, 1, 0.8f, true));
                bench.engine.setNote (0, 0, 0, 0, { length, type });
                return countLouderThan (bench.play (24000), 0.01f);
            };

            expectEquals (hits (NoteType::roll2, 0), 2);
            expectEquals (hits (NoteType::roll3, 0), 3);
            expectEquals (hits (NoteType::roll4, 0), 4);
            expectEquals (hits (NoteType::roll2, 3), 6);

            Bench bench (makeSample (48000, 1, 0.8f, true));
            bench.engine.setNote (0, 0, 2, 0, { 1, NoteType::roll3 });
            const auto out = bench.play (24000);
            expect (out.getSample (0, 12000) > 0.3f && out.getSample (0, 14000) > 0.3f && out.getSample (0, 16000) > 0.3f);
        }

        beginTest ("a slide bends the ringing sound to the new pitch, without a new hit");
        {
            Bench bench (makeSine (200.0, 4 * 48000, 0.5f));
            bench.engine.setNote (0, 0, 0, 0, {});
            bench.engine.setNote (0, 0, 4, 12, { 4, NoteType::slide });      // steps 4..7: 24000..48000

            const auto out = bench.play (72000);
            expectWithinAbsoluteError (zeroCrossings (out, 6000, 18000), 100, 2);    // 200 Hz
            expectWithinAbsoluteError (zeroCrossings (out, 30000, 42000), 141, 12);  // on the way
            expectWithinAbsoluteError (zeroCrossings (out, 54000, 66000), 200, 3);   // 400 Hz
            expect (out.getMagnitude (0, 72000) < 0.26f);                            // one voice, not two

            float last = 0.0f;
            expectLessThan (biggestStep (out, last), 0.02f);
        }

        beginTest ("a slide with nothing sounding plays as a note, and a slide keeps a short note going");
        {
            Bench alone (makeSample (48000, 1, 0.8f, true));
            alone.engine.setNote (0, 0, 0, 0, { 0, NoteType::slide });
            expectEquals (countLouderThan (alone.play (24000), 0.01f), 1);

            Bench kept (makeSwell (5 * 48000, 0.2f));
            kept.engine.setNote (0, 0, 0, 0, { 2 });
            kept.engine.setNote (0, 0, 1, 5, { 3, NoteType::slide });
            const auto out = kept.play (30000);
            expect (out.getMagnitude (18000, 5000) > 0.05f);
            expectEquals (out.getMagnitude (24300, 5700), 0.0f);
        }

        beginTest ("a slide right where a note ends bends it instead of hitting again");
        {
            for (const bool cuts : { false, true })
            {
                Bench bench (makeRamp (96000));
                bench.engine.setCutsItself (0, cuts);
                bench.engine.setNote (0, 0, 0, 0, { 4 });
                bench.engine.setNote (0, 0, 4, 12, { 2, NoteType::slide });       // starts as the note ends
                const auto out = bench.play (40000);

                expect (out.getSample (0, 24600) > 0.1f);                          // still far into the sound
                float last = 0.0f;
                expectLessThan (biggestStep (out, last), 0.001f);
                expectEquals (out.getMagnitude (36500, 3500), 0.0f);              // ends with the slide
            }
        }

        beginTest ("a slide placed with a new note does not keep the one that just ended");
        {
            Bench bench (makeSwell (5 * 48000, 0.2f));
            bench.engine.setNote (0, 0, 0, 0, { 4 });
            bench.engine.setNote (0, 0, 4, 0, { 2 });
            bench.engine.setNote (0, 0, 4, 5, { 2, NoteType::slide });
            const auto out = bench.play (36000);
            expect (out.getMagnitude (25000, 8000) < 0.12f);
        }

        beginTest ("notes starting together on a self-cutting channel all sound");
        {
            Bench bench (makeSwell (5 * 48000, 0.2f));
            bench.engine.setCutsItself (0, true);
            bench.engine.setNote (0, 0, 0, 0, {});
            bench.engine.setNote (0, 0, 0, 7, {});
            expectWithinAbsoluteError (bench.play (6000).getMagnitude (3000, 3000), 2.0f * 0.2f * half, 0.01f);
        }

        beginTest ("a long note ends by itself after the pattern is changed");
        {
            Bench bench (makeSwell (10 * 48000, 0.2f));
            bench.engine.setNote (0, 0, 0, 0, { 16 });
            bench.play (6000);
            bench.engine.setPattern (1);
            expect (render (bench.engine, 89000).getMagnitude (80000, 9000) > 0.05f);
            render (bench.engine, 2000);
            expectEquals (render (bench.engine, 6000).getMagnitude (0, 6000), 0.0f);
        }

        beginTest ("notes are kept as written, clipped to the pattern, and steps still work");
        {
            Engine e;
            e.setNote (0, 2, 14, -5, { 16, NoteType::roll3 });
            expect (e.getNote (0, 2, 14, -5).has_value());
            expectEquals (e.getNote (0, 2, 14, -5)->length, 2);
            expect (e.getNote (0, 2, 14, -5)->type == NoteType::roll3);
            expect (e.getStep (0, 2, 14));

            e.setStep (0, 2, 14, true);                       // already has a note
            expect (! e.getNote (0, 2, 14, 0).has_value());
            e.setStep (0, 2, 14, false);
            expect (! e.getNote (0, 2, 14, -5).has_value());

            e.setStep (0, 2, 3, true);
            expectEquals (e.getNote (0, 2, 3, 0)->length, 0);
            e.removeNote (0, 2, 3, 0);
            expect (! e.getStep (0, 2, 3));

            e.setNote (0, 2, 0, 13, {});                      // outside the keyboard
            expect (! e.getStep (0, 2, 0));
        }

        beginTest ("clearing a channel takes away its notes and its sound");
        {
            Engine e;
            e.setSample (7, makeSample (48000, 1, 0.8f, true));
            e.setStep (0, 7, 0, true);
            e.setNote (3, 7, 5, 4, { 2 });
            e.setMuted (7, true);
            e.clearChannel (7);
            expect (! e.hasSample (7) && ! e.isMuted (7));
            expect (! e.getStep (0, 7, 0) && ! e.getStep (3, 7, 5));
        }

        beginTest ("a key of the piano roll auditions its own pitch");
        {
            Bench bench (makeRamp (48000));
            bench.engine.audition (0, 12);
            expectWithinAbsoluteError (render (bench.engine, 4000).getSample (0, 1000), 2000.0f / 48000.0f * half, 0.0001f);
        }

        // 120 BPM at 48 kHz: a bar is 96000 samples. A one-sample hit shows where notes start.
        const auto songBench = [] (Engine& e)
        {
            e.prepare (48000, 96000);
            e.setBpm (120);
            e.setVolume (0, 1.0f);
            e.setSample (0, makeSample (48000, 1, 0.8f, true));
            e.setStep (0, 0, 0, true);                       // pattern 1: the first beat
            e.setStep (1, 0, 4, true);                       // pattern 2: the second beat
            e.setSongMode (true);
        };
        const auto bar = [] (Engine& e) { return render (e, 96000); };
        const auto hitAt = [] (const juce::AudioBuffer<float>& b, int sample) { return b.getSample (0, sample); };

        beginTest ("a song plays its bars in order and then starts again");
        {
            Engine e;
            songBench (e);
            e.setClip (0, 0, 0);
            e.setClip (0, 1, 1);
            expectEquals (e.songLength(), 2);
            e.setPlaying (true);

            auto out = bar (e);
            expect (hitAt (out, 0) > 0.3f && countLouderThan (out, 0.01f) == 1);
            expectEquals (e.getPlayingBar(), 0);
            out = bar (e);
            expect (hitAt (out, 24000) > 0.3f && countLouderThan (out, 0.01f) == 1);
            expectEquals (e.getPlayingBar(), 1);
            out = bar (e);
            expect (hitAt (out, 0) > 0.3f);
            expectEquals (e.getPlayingBar(), 0);
        }

        beginTest ("patterns placed in one bar play together, the same one twice only once");
        {
            Engine e;
            songBench (e);
            e.setClip (0, 0, 0);
            e.setClip (2, 0, 1);
            e.setClip (4, 0, 0);
            e.setPlaying (true);
            const auto out = bar (e);
            expectEquals (countLouderThan (out, 0.01f), 2);
            expectWithinAbsoluteError (hitAt (out, 0), 0.8f * half, 0.001f);
        }

        beginTest ("an empty bar is silent, and so is an empty playlist");
        {
            Engine e;
            songBench (e);
            e.setPlaying (true);
            expectEquals (bar (e).getMagnitude (0, 96000), 0.0f);
            expectEquals (e.getPlayingBar(), -1);
            expectEquals (e.songLength(), 0);

            e.setPlaying (false);
            bar (e);
            e.setClip (0, 1, 0);
            e.setPlaying (true);
            expectEquals (bar (e).getMagnitude (0, 96000), 0.0f);
            expect (hitAt (bar (e), 0) > 0.3f);
        }

        beginTest ("playback starts at the chosen bar, from the top when it is past the end");
        {
            Engine e;
            songBench (e);
            e.setClip (0, 0, 0);
            e.setClip (0, 1, 1);
            e.setStartBar (1);
            e.setPlaying (true);
            expect (hitAt (bar (e), 24000) > 0.3f);

            e.setPlaying (false);
            bar (e);
            e.setStartBar (7);
            e.setPlaying (true);
            expect (hitAt (bar (e), 0) > 0.3f);
        }

        beginTest ("pattern mode takes no notice of the playlist");
        {
            Engine e;
            songBench (e);
            e.setSongMode (false);
            e.setClip (0, 0, 1);
            e.setPlaying (true);
            expect (hitAt (bar (e), 0) > 0.3f);
            expectEquals (e.getPlayingBar(), -1);
        }

        beginTest ("removing every clip while the song plays leaves silence, not a stuck bar");
        {
            Engine e;
            songBench (e);
            e.setClip (0, 0, 0);
            e.setPlaying (true);
            bar (e);
            e.removeClip (0, 0);
            expectEquals (bar (e).getMagnitude (0, 96000), 0.0f);
            e.setClip (0, 0, 0);
            bar (e);
            expect (hitAt (bar (e), 0) > 0.3f);
        }

        beginTest ("a long note goes on into the next bar");
        {
            Engine e;
            e.prepare (48000, 96000);
            e.setBpm (120);
            e.setSample (0, makeSwell (5 * 48000, 0.2f));
            e.setNote (0, 0, 14, 0, { 0 });
            e.setClip (0, 0, 0);
            e.setClip (0, 1, 1);
            e.setSongMode (true);
            e.setPlaying (true);
            bar (e);
            expect (bar (e).getMagnitude (10000, 1000) > 0.05f);
        }

        beginTest ("there is something to hear only when the song or the pattern has it");
        {
            Engine e;
            e.setSample (0, makeSample (48000, 1, 0.8f, true));
            e.setStep (1, 0, 0, true);
            expect (! e.somethingToHear());
            e.setSongMode (true);
            expect (! e.somethingToHear());
            e.setClip (3, 5, 1);
            expect (e.somethingToHear());
        }

        beginTest ("a pattern can be copied over another and cleared");
        {
            Engine e;
            e.setNote (0, 2, 3, 5, { 2, NoteType::roll3 });
            e.setStep (6, 1, 1, true);
            e.copyPattern (0, 6);
            expect (e.getNote (6, 2, 3, 5).has_value() && e.getNote (6, 2, 3, 5)->type == NoteType::roll3);
            expect (! e.getStep (6, 1, 1) && e.getStep (0, 2, 3));
            e.clearPattern (6);
            expect (! e.getStep (6, 2, 3) && e.getStep (0, 2, 3));
        }

        beginTest ("clips outside the playlist are ignored");
        {
            Engine e;
            e.setClip (Engine::numTracks, 0, 0);
            e.setClip (0, Engine::maxBars, 0);
            e.setClip (0, 0, Engine::numPatterns);
            e.setClip (-1, -1, -1);
            expectEquals (e.songLength(), 0);
            expect (! e.getClip (0, 0).has_value());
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
