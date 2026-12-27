#include "WavExport.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include "Project.h"
#include "Text.h"

namespace
{
    constexpr double exportRate = 44100.0;
    constexpr int blockSize = 512;
    constexpr int bitsPerSample = 24;
    constexpr int patternRepeats = 4;
    constexpr int warmUp = (int) (0.5 * exportRate);
    // A sound can be 30 s, twice that an octave down, and then the echo and reverb.
    constexpr int longestRingOut = (int) (75 * exportRate);
    constexpr int quietKept = (int) exportRate;            // the silence at the end of the file
    constexpr int quietAfterPlugins = (int) (5 * exportRate);   // their echoes can leave long gaps
    constexpr float silence = 1.0e-4f;                     // -80 dB

    /** Plays the engine from the start into the writer until it has been quiet for that long,
        keeping one second of the quiet. Returns the frames written, -1 on failure. */
    juce::int64 render (Engine& engine, juce::AudioFormatWriter& writer, int quietToEnd, float& loudest)
    {
        juce::AudioBuffer<float> block (2, blockSize);
        juce::AudioBuffer<float> held (2, quietToEnd + blockSize);   // quiet that may turn out to be a pause
        juce::int64 written = 0;
        int ringing = 0, quiet = 0;
        engine.setPlaying (true);

        const auto write = [&] (const juce::AudioBuffer<float>& audio, int length)
        {
            if (length > 0 && ! writer.writeFromAudioSampleBuffer (audio, 0, length))
                return false;

            written += length;
            return true;
        };

        while (ringing < longestRingOut && quiet < quietToEnd)
        {
            engine.process (block);
            loudest = juce::jmax (loudest, block.getMagnitude (0, blockSize));

            if (engine.hasFinished())
            {
                ringing += blockSize;

                // A pause inside a sound is not its end.
                if (! engine.isSounding() && block.getMagnitude (0, blockSize) < silence)
                {
                    for (int side = 0; side < 2; ++side)
                        held.copyFrom (side, quiet, block, side, 0, blockSize);

                    quiet += blockSize;
                    continue;
                }
            }

            if (! write (held, quiet) || ! write (block, blockSize))
                return -1;

            quiet = 0;
        }

        return write (held, juce::jmin (quiet, quietKept)) ? written : -1;
    }
}

juce::Result exportWav (const Engine& live, const ChannelList& channels, const juce::File& file, const PluginMaker& makePlugin)
{
    if (! live.somethingToHear())
        return juce::Result::fail (utf8 ("Nie ma czego zapisać: w tym, co gra Play, nic nie słychać."));

    // A second engine gets a copy of the project, so the one on screen is not disturbed.
    auto engine = std::make_unique<Engine>();
    ChannelList copy (*engine);

    if (const auto read = readProject (writeProject (live, channels), *engine, copy, makePlugin); read.failed())
        return read;

    bool plugins = false;

    for (const auto& strip : copy.strips())
    {
        engine->setSample (strip.slot, live.getSample (strip.slot));

        if (live.getInstrument (strip.slot) == nullptr)
            continue;

        const auto instrument = engine->getInstrument (strip.slot);

        if (instrument == nullptr)
            return juce::Result::fail (utf8 ("Nie udało się wczytać wtyczki z kanału ") + strip.name
                                       + utf8 (" do eksportu."));

        instrument->setOffline();
        plugins = true;
    }

    engine->setBarLimit (engine->isSongMode() ? engine->songLength() : patternRepeats);
    engine->prepare (exportRate, blockSize);

    // A plugin may still be taking its settings in; let it run a moment before the beat starts.
    if (plugins)
    {
        juce::AudioBuffer<float> block (2, blockSize);

        for (int done = 0; done < warmUp; done += blockSize)
            engine->process (block);
    }

    const auto failed = juce::Result::fail (utf8 ("Nie udało się zapisać: ") + file.getFullPathName());

    if (file.isDirectory() || file.getParentDirectory().createDirectory().failed())
        return failed;

    // Written aside: the old file is given up only for a complete new one.
    const juce::TemporaryFile temporary (file);
    juce::int64 frames = -1;
    float loudest = 0.0f;

    {
        std::unique_ptr<juce::OutputStream> stream = temporary.getFile().createOutputStream();

        if (stream == nullptr)
            return failed;

        auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions()
                                                                          .withSampleRate (exportRate)
                                                                          .withNumChannels (2)
                                                                          .withBitsPerSample (bitsPerSample));

        if (writer == nullptr)
            return failed;

        frames = render (*engine, *writer, plugins ? quietAfterPlugins : quietKept, loudest);

        if (frames < 0 || ! writer->flush())
            return failed;
    }

    if (loudest < silence)
        return juce::Result::fail (utf8 ("Plik byłby cichy: sprawdź wyciszone kanały i głośność w mikserze."));

    // Errors of the last write go unreported; a short file gives them away.
    if (temporary.getFile().getSize() < frames * 2 * bitsPerSample / 8
        || ! temporary.overwriteTargetFileWithTemporary())
        return failed;

    return juce::Result::ok();
}
