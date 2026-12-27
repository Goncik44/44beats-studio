#include "Engine.h"
#include <algorithm>
#include <cmath>

namespace
{
    std::shared_ptr<const Sample> resample (const std::shared_ptr<const Sample>& in, double rate)
    {
        if (in == nullptr || rate <= 0.0)
            return nullptr;

        if (juce::approximatelyEqual (in->sampleRate, rate))
            return in;

        const double ratio = in->sampleRate / rate;
        const int channels = in->audio.getNumChannels();
        const int inputLength = in->audio.getNumSamples();
        const int length = juce::jmax (1, juce::roundToInt (inputLength / ratio));

        // The interpolator answers a few samples late; render that much extra and cut it off.
        const int latency = juce::roundToInt (juce::LagrangeInterpolator::getBaseLatency() / ratio);
        const int padding = 16 + (int) std::ceil (ratio * (latency + 2));

        auto out = std::make_shared<Sample>();
        out->sampleRate = rate;
        out->audio.setSize (channels, length);

        juce::AudioBuffer<float> padded (1, inputLength + padding), stretched (1, length + latency);

        for (int ch = 0; ch < channels; ++ch)
        {
            padded.clear();
            padded.copyFrom (0, 0, in->audio, ch, 0, inputLength);

            juce::LagrangeInterpolator interpolator;
            interpolator.process (ratio, padded.getReadPointer (0), stretched.getWritePointer (0),
                                  length + latency, padded.getNumSamples(), 0);

            out->audio.copyFrom (ch, 0, stretched, 0, latency, length);
        }

        return out;
    }
}

void Engine::prepare (double sampleRate, int maxBlock)
{
    const juce::ScopedLock lock (controlLock);
    deviceRate = sampleRate;
    clock.prepare (sampleRate);
    makeBuffers (maxBlock);

    echo.prepare (sampleRate);
    // Settings first: setSampleRate then starts from them, not from the defaults' dry signal.
    reverb.setParameters ({ 0.7f, 0.5f, 0.33f, 0.0f, 1.0f, 0.0f });   // room, damping, wet, dry, width
    reverb.setSampleRate (sampleRate);
    reverb.reset();
    ducker.reset();
    limiter.gain = 1.0f;
    limiterMix = limiterOn ? 1.0f : 0.0f;
    reverbTail = echoTail = 0;
    masterGain = masterVolume;
    channels[(size_t) previewSlot].source = nullptr;       // an old preview must not replay

    for (auto& channel : channels)
    {
        channel.player.reset (juce::roundToInt (sampleRate * 0.005));
        channel.lowPass.reset();
        channel.driveMix = channel.filterMix = channel.duckMix = channel.echoSend = channel.reverbSend = 0.0f;
        publish (channel);

        if (channel.synth != nullptr)
            channel.synth->prepare (sampleRate, blockSize);

        channel.activeSynth = channel.synth;           // process() is not running
        channel.pendingSynth = nullptr;
        channel.hasPendingSynth = false;
        channel.held.fill (0);
        channel.tried.fill (0);
        channel.midi.clear();
    }

    for (int c = 0; c < maxChannels; ++c)
        settle (c);
}

void Engine::setEffect (int channel, Effect effect, bool on) noexcept
{
    if (isChannel (channel))
        channels[(size_t) channel].effects[(size_t) effect] = on;
}

bool Engine::hasEffect (int channel, Effect effect) const noexcept
{
    return isChannel (channel) && channels[(size_t) channel].effects[(size_t) effect];
}

void Engine::setFilter (int channel, float amount) noexcept
{
    if (isChannel (channel))
        channels[(size_t) channel].filter = juce::jlimit (0.0f, 1.0f, amount);
}

float Engine::getFilter (int channel) const noexcept
{
    return isChannel (channel) ? channels[(size_t) channel].filter.load() : 1.0f;
}

void Engine::setSidechainSource (int channel) noexcept
{
    if (isChannel (channel))
        sidechainSource = channel;
}

void Engine::setMasterVolume (float volume) noexcept
{
    masterVolume = juce::jlimit (0.0f, 1.0f, volume);
}

std::shared_ptr<const Sample> Engine::getSample (int channel) const
{
    const juce::ScopedLock lock (controlLock);
    return isChannel (channel) ? channels[(size_t) channel].source : nullptr;
}

bool Engine::isSounding() const noexcept
{
    for (const auto& channel : channels)
        if (channel.player.isBusy())
            return true;

    return false;
}

void Engine::makeBuffers (int maxBlock)
{
    blockSize = juce::jmax (1, maxBlock);

    for (auto& channel : channels)
    {
        channel.bus.setSize (2, blockSize);
        channel.midi.ensureSize (4096);                // notes are added without allocating
    }

    synthOut.setSize (2, blockSize);
    master.setSize (2, blockSize);
    echoIn.setSize (2, blockSize);
    reverbIn.setSize (2, blockSize);
    beforeLimit.setSize (2, blockSize);
    duckCurve.assign ((size_t) blockSize, 1.0f);
}

void Engine::setSample (int channel, std::shared_ptr<const Sample> sample)
{
    if (! isChannel (channel))
        return;

    const juce::ScopedLock lock (controlLock);

    if (sample != nullptr)
        setInstrument (channel, nullptr);

    channels[(size_t) channel].source = std::move (sample);
    publish (channels[(size_t) channel]);
}

bool Engine::hasSample (int channel) const
{
    const juce::ScopedLock lock (controlLock);
    return isChannel (channel) && channels[(size_t) channel].source != nullptr;
}

void Engine::setInstrument (int index, std::shared_ptr<Instrument> instrument)
{
    if (! isChannel (index))
        return;

    const juce::ScopedLock lock (controlLock);
    auto& channel = channels[(size_t) index];

    if (instrument == channel.synth)
        return;

    if (instrument != nullptr)
    {
        if (deviceRate > 0.0)
            instrument->prepare (deviceRate, blockSize);       // before the audio thread can see it

        if (channel.source != nullptr)
        {
            channel.source = nullptr;
            publish (channel);
        }
    }

    channel.synth = std::move (instrument);
    handOver (channel);
}

std::shared_ptr<Instrument> Engine::getInstrument (int channel) const
{
    const juce::ScopedLock lock (controlLock);
    return isChannel (channel) ? channels[(size_t) channel].synth : nullptr;
}

bool Engine::hasSound (int channel) const
{
    return hasSample (channel) || getInstrument (channel) != nullptr;
}

void Engine::handOver (Channel& channel)
{
    std::shared_ptr<Instrument> old;                   // destroyed here, never on the audio thread

    {
        const juce::SpinLock::ScopedLockType lock (swapLock);
        old = std::move (channel.pendingSynth);
        channel.pendingSynth = channel.synth;
        channel.hasPendingSynth = true;
    }
}

void Engine::publish (Channel& channel)
{
    auto next = resample (channel.source, deviceRate);
    std::shared_ptr<const Sample> old;

    {
        const juce::SpinLock::ScopedLockType lock (swapLock);
        old = std::move (channel.pending);
        channel.pending = std::move (next);
        channel.hasPending = true;
    }
}

void Engine::preview (std::shared_ptr<const Sample> sample)
{
    const juce::ScopedLock lock (controlLock);
    channels[(size_t) previewSlot].source = std::move (sample);
    publish (channels[(size_t) previewSlot]);
}

void Engine::setStep (int patternIndex, int channel, int step, bool on) noexcept
{
    if (! isStep (patternIndex, channel, step))
        return;

    if (on)
    {
        if (! getStep (patternIndex, channel, step))
            setNote (patternIndex, channel, step, 0, {});

        return;
    }

    for (int pitch = minPitch; pitch <= maxPitch; ++pitch)
        removeNote (patternIndex, channel, step, pitch);
}

bool Engine::getStep (int patternIndex, int channel, int step) const noexcept
{
    if (isStep (patternIndex, channel, step))
        for (int pitch = minPitch; pitch <= maxPitch; ++pitch)
            if (notes[cellIndex (patternIndex, channel, step, pitch)].load() != 0)
                return true;

    return false;
}

void Engine::setNote (int patternIndex, int channel, int step, int pitch, Note note) noexcept
{
    if (! isStep (patternIndex, channel, step) || pitch < minPitch || pitch > maxPitch)
        return;

    const auto length = (unsigned) juce::jlimit (0, numSteps - step, note.length);
    notes[cellIndex (patternIndex, channel, step, pitch)] = 0x8000u | ((unsigned) note.type << 8) | length;
}

void Engine::removeNote (int patternIndex, int channel, int step, int pitch) noexcept
{
    if (isStep (patternIndex, channel, step) && pitch >= minPitch && pitch <= maxPitch)
        notes[cellIndex (patternIndex, channel, step, pitch)] = 0;
}

std::optional<Note> Engine::getNote (int patternIndex, int channel, int step, int pitch) const noexcept
{
    if (! isStep (patternIndex, channel, step) || pitch < minPitch || pitch > maxPitch)
        return {};

    return unpack (notes[cellIndex (patternIndex, channel, step, pitch)].load());
}

bool Engine::hasNotes (int patternIndex, int channel) const noexcept
{
    for (int step = 0; step < numSteps; ++step)
        if (getStep (patternIndex, channel, step))
            return true;

    return false;
}

void Engine::clearChannel (int channel)
{
    if (! isChannel (channel))
        return;

    for (int p = 0; p < numPatterns; ++p)
        for (int step = 0; step < numSteps; ++step)
            setStep (p, channel, step, false);

    setSample (channel, nullptr);
    setInstrument (channel, nullptr);
    setVolume (channel, 0.8f);
    setMuted (channel, false);
    setCutsItself (channel, false);

    for (const auto effect : { Effect::drive, Effect::reverb, Effect::echo, Effect::sidechain })
        setEffect (channel, effect, false);

    setFilter (channel, 1.0f);
}

void Engine::setPattern (int newPattern) noexcept
{
    if (newPattern >= 0 && newPattern < numPatterns)
        pattern = newPattern;
}

void Engine::copyPattern (int from, int to) noexcept
{
    if (from < 0 || from >= numPatterns || to < 0 || to >= numPatterns || from == to)
        return;

    for (int c = 0; c < maxChannels; ++c)
        for (int step = 0; step < numSteps; ++step)
            for (int pitch = minPitch; pitch <= maxPitch; ++pitch)
                notes[cellIndex (to, c, step, pitch)] = notes[cellIndex (from, c, step, pitch)].load();
}

void Engine::clearPattern (int patternIndex) noexcept
{
    if (patternIndex < 0 || patternIndex >= numPatterns)
        return;

    for (int c = 0; c < maxChannels; ++c)
        for (int step = 0; step < numSteps; ++step)
            for (int pitch = minPitch; pitch <= maxPitch; ++pitch)
                notes[cellIndex (patternIndex, c, step, pitch)] = 0;
}

void Engine::setClip (int track, int bar, int patternIndex) noexcept
{
    if (track >= 0 && track < numTracks && bar >= 0 && bar < maxBars && patternIndex >= 0 && patternIndex < numPatterns)
        clips[(size_t) track][(size_t) bar] = patternIndex + 1;
}

void Engine::removeClip (int track, int bar) noexcept
{
    if (track >= 0 && track < numTracks && bar >= 0 && bar < maxBars)
        clips[(size_t) track][(size_t) bar] = 0;
}

std::optional<int> Engine::getClip (int track, int bar) const noexcept
{
    if (track < 0 || track >= numTracks || bar < 0 || bar >= maxBars)
        return {};

    const int stored = clips[(size_t) track][(size_t) bar].load();
    return stored > 0 ? std::optional<int> (stored - 1) : std::nullopt;
}

int Engine::songLength() const noexcept
{
    for (int bar = maxBars - 1; bar >= 0; --bar)
        for (const auto& track : clips)
            if (track[(size_t) bar].load (std::memory_order_relaxed) != 0)
                return bar + 1;

    return 0;
}

bool Engine::somethingToHear() const
{
    std::array<bool, numPatterns> used {};

    if (songMode)
    {
        for (int track = 0; track < numTracks; ++track)
            for (int bar = 0; bar < maxBars; ++bar)
                if (const auto clip = getClip (track, bar))
                    used[(size_t) *clip] = true;
    }
    else
    {
        used[(size_t) pattern.load()] = true;
    }

    for (int c = 0; c < maxChannels; ++c)
        if (hasSound (c))
            for (int p = 0; p < numPatterns; ++p)
                if (used[(size_t) p] && hasNotes (p, c))
                    return true;

    return false;
}

void Engine::setVolume (int channel, float volume) noexcept
{
    if (isChannel (channel))
        channels[(size_t) channel].volume = juce::jlimit (0.0f, 1.0f, volume);
}

float Engine::getVolume (int channel) const noexcept
{
    return isChannel (channel) ? channels[(size_t) channel].volume.load() : 0.0f;
}

void Engine::setMuted (int channel, bool muted) noexcept
{
    if (isChannel (channel))
        channels[(size_t) channel].muted = muted;
}

bool Engine::isMuted (int channel) const noexcept
{
    return isChannel (channel) && channels[(size_t) channel].muted;
}

void Engine::setCutsItself (int channel, bool cuts) noexcept
{
    if (isChannel (channel))
        channels[(size_t) channel].cutsItself = cuts;
}

void Engine::audition (int channel, int pitch) noexcept
{
    if (! isChannel (channel))
        return;

    auditionPitch[(size_t) channel] = juce::jlimit (minPitch, maxPitch, pitch);
    auditions.fetch_or (1u << channel);
}

void Engine::takeNewSamples (int numSamples) noexcept
{
    if (! swapLock.tryEnter())
        return;

    for (int c = 0; c <= maxChannels; ++c)
    {
        auto& channel = channels[(size_t) c];

        if (channel.hasPendingSynth)
        {
            channel.activeSynth.swap (channel.pendingSynth);   // the old one is freed on the window thread
            channel.hasPendingSynth = false;
            channel.held.fill (0);                             // those notes were the old one's
            channel.tried.fill (0);
            settle (c);
        }

        if (! channel.hasPending)
            continue;

        channel.player.render (channel.bus, 0, numSamples, 1.0f, 0.0f);            // the old sound fades out
        channel.player.stopAll();
        channel.player.sample.swap (channel.pending);                    // freed later, on the window thread
        channel.hasPending = false;

        if (&channel == &channels[(size_t) previewSlot] && channel.player.sample != nullptr)
        {
            for (auto& other : channels)
                other.player.fadePreviews();

            channel.gain = targetGain (channel);
            channel.player.start (0.0, 0, true);
        }
    }

    swapLock.exit();
}

int Engine::slideTicksAt (int patternIndex, int channel, int step) const noexcept
{
    int ticks = 0;

    for (int pitch = minPitch; pitch <= maxPitch; ++pitch)
    {
        const auto note = unpack (notes[cellIndex (patternIndex, channel, step, pitch)].load (std::memory_order_relaxed));

        if (! note.has_value())
            continue;

        if (note->type != NoteType::slide)
            return -1;

        ticks = juce::jmax (ticks, juce::jmax (1, note->length) * Clock::ticksPerStep);
    }

    return ticks;
}

int Engine::patternsNow (int tick, int* playingNow) noexcept
{
    const int limit = barLimit;

    if (tick == 0 && limit > 0 && ++barsPlayed > limit)
        finished = true;

    if (finished)
    {
        playingBar = -1;
        return 0;
    }

    if (! songMode)
    {
        playingBar = -1;
        songBar = startBar;
        barStarted = false;
        playingNow[0] = pattern.load();
        return 1;
    }

    if (tick == 0)
    {
        if (barStarted)
            ++songBar;

        barStarted = true;
    }

    const int length = songLength();

    if (songBar >= length)
        songBar = 0;

    playingBar = length > 0 ? songBar : -1;
    int count = 0;

    for (const auto& track : clips)
    {
        const int stored = track[(size_t) songBar].load (std::memory_order_relaxed);

        // The same pattern on two tracks plays once, not twice as loud.
        if (stored > 0 && std::find (playingNow, playingNow + count, stored - 1) == playingNow + count)
            playingNow[count++] = stored - 1;
    }

    return count;
}

void Engine::noteOff (Channel& channel, int pitch, int offset) noexcept
{
    const auto i = (size_t) (pitch - minPitch);
    channel.held[i] = channel.tried[i] = 0;
    channel.midi.addEvent (juce::MidiMessage::noteOff (1, middleNote + pitch), offset);
}

void Engine::noteOn (Channel& channel, int pitch, int offset, int ticks) noexcept
{
    const auto i = (size_t) (pitch - minPitch);

    if (channel.held[i] > 0 || channel.tried[i] > 0)
        noteOff (channel, pitch, offset);                  // released before it starts again

    channel.midi.addEvent (juce::MidiMessage::noteOn (1, middleNote + pitch, (juce::uint8) 100), offset);
    channel.held[i] = ticks;
}

void Engine::releaseTried (Channel& channel, int offset) noexcept
{
    for (int pitch = minPitch; pitch <= maxPitch; ++pitch)
        if (channel.tried[(size_t) (pitch - minPitch)] > 0)
            noteOff (channel, pitch, offset);
}

void Engine::releaseAll (Channel& channel, int offset) noexcept
{
    for (int pitch = minPitch; pitch <= maxPitch; ++pitch)
        if (channel.held[(size_t) (pitch - minPitch)] > 0 || channel.tried[(size_t) (pitch - minPitch)] > 0)
            noteOff (channel, pitch, offset);
}

void Engine::playInstruments (int numSamples, const Transport& transport) noexcept
{
    for (int c = 0; c < maxChannels; ++c)
    {
        auto& channel = channels[(size_t) c];

        if (channel.activeSynth == nullptr)
            continue;

        juce::AudioBuffer<float> out (synthOut.getArrayOfWritePointers(), 2, numSamples);
        out.clear();
        channel.activeSynth->process (out, channel.midi, transport);

        for (int side = 0; side < 2; ++side)
        {
            auto* data = out.getWritePointer (side);

            for (int i = 0; i < numSamples; ++i)           // a broken plugin must not poison the echo
                if (! std::isfinite (data[i]))
                    data[i] = 0.0f;

            channel.bus.addFrom (side, 0, data, numSamples);
        }
    }
}

void Engine::playTick (int tick, int offset) noexcept
{
    const int step = tick / Clock::ticksPerStep;
    const bool onTheStep = tick % Clock::ticksPerStep == 0;

    int playingNow[numTracks] {};
    const int patternCount = patternsNow (tick, playingNow);

    if (onTheStep)
        playingStep = step;

    for (int c = 0; c < maxChannels; ++c)
    {
        auto& channel = channels[(size_t) c];
        auto& player = channel.player;

        // A note ending exactly where a slide starts is still there to be bent,
        // unless a new note starts there too and the slide belongs to that one.
        if (onTheStep)
        {
            int ticks = 0;
            bool newNote = false;

            for (int i = 0; i < patternCount; ++i)
            {
                const int here = slideTicksAt (playingNow[i], c, step);
                newNote = newNote || here < 0;
                ticks = juce::jmax (ticks, here);
            }

            if (ticks > 0 && ! newNote)
                player.hold (ticks + 1);                   // one for the tick below
        }

        player.tick();                                     // notes with a length run out

        for (int pitch = minPitch; pitch <= maxPitch; ++pitch)
            if (auto& left = channel.held[(size_t) (pitch - minPitch)]; left > 0 && --left == 0)
                noteOff (channel, pitch, offset);

        const bool instrument = channel.activeSynth != nullptr;

        if (player.sample == nullptr && ! instrument)
            continue;

        bool cut = false;                                  // notes starting together do not cut each other

        // gate: ticks a sample may sound (0 = all of it); noteTicks: how long an instrument's note is.
        const auto hit = [&] (int pitch, int gate, int noteTicks)
        {
            if (instrument)
            {
                noteOn (channel, pitch, offset, noteTicks > 0 ? noteTicks : Clock::ticksPerStep);
            }
            else
            {
                if (channel.cutsItself && ! cut)
                    player.cut();

                cut = true;
                player.start (pitch, gate);
            }

            if (c == sidechainSource.load() && ! channel.muted && channel.volume.load() > 0.0f)
                ducker.trigger (juce::roundToInt (deviceRate * 0.003));
        };

        // Notes starting here, and rolls still running since an earlier step.
        for (int i = 0; i < patternCount; ++i)
            for (int from = 0; from <= step; ++from)
                for (int pitch = minPitch; pitch <= maxPitch; ++pitch)
                {
                    const auto note = unpack (notes[cellIndex (playingNow[i], c, from, pitch)].load (std::memory_order_relaxed));

                    if (! note.has_value())
                        continue;

                    if (note->type == NoteType::normal)
                    {
                        if (from == step && onTheStep)
                            hit (pitch, note->length * Clock::ticksPerStep, note->length * Clock::ticksPerStep);
                    }
                    else if (note->type != NoteType::slide)
                    {
                        const int hitsPerStep = (int) note->type - (int) NoteType::roll2 + 2;
                        const int every = Clock::ticksPerStep / hitsPerStep;
                        const int end = (from + juce::jmax (1, note->length)) * Clock::ticksPerStep;

                        if (tick < end && (tick - from * Clock::ticksPerStep) % every == 0)
                            hit (pitch, note->length == 0 ? 0 : end - tick, every);
                    }
                }

        if (! onTheStep)
            continue;

        // Slides come last, so one placed with a note bends that note.
        for (int i = 0; i < patternCount; ++i)
            for (int pitch = minPitch; pitch <= maxPitch; ++pitch)
            {
                const auto note = unpack (notes[cellIndex (playingNow[i], c, step, pitch)].load (std::memory_order_relaxed));

                if (! note.has_value() || note->type != NoteType::slide)
                    continue;

                const int ticks = juce::jmax (1, note->length) * Clock::ticksPerStep;

                if (! player.slide (pitch, ticks, juce::roundToInt (ticks * clock.samplesPerTick())))
                    hit (pitch, note->length * Clock::ticksPerStep, ticks);
            }
    }
}

void Engine::renderChannels (int from, int to) noexcept
{
    if (to <= from)
        return;

    for (auto& channel : channels)
        channel.player.render (channel.bus, from, to - from, 1.0f, 1.0f);

    // Back up over about a quarter of a beat, whatever the tempo.
    const auto release = (float) (1.0 - std::exp (-1.0 / juce::jmax (1.0, deviceRate * 15.0 / bpm.load())));
    ducker.fill (duckCurve.data() + from, to - from, release);
}

void Engine::settle (int c) noexcept
{
    auto& channel = channels[(size_t) c];
    const auto switched = [&channel] (Effect effect) { return channel.effects[(size_t) effect] ? 1.0f : 0.0f; };

    channel.gain = targetGain (channel);
    channel.driveMix = switched (Effect::drive);
    channel.echoSend = switched (Effect::echo);
    channel.reverbSend = switched (Effect::reverb);
    channel.duckMix = c != sidechainSource.load() ? switched (Effect::sidechain) : 0.0f;
    channel.cutoff = channel.filter.load();
    channel.filterMix = channel.cutoff < 1.0f ? 1.0f : 0.0f;
}

void Engine::applyEffects (Channel& channel, int numSamples) noexcept
{
    // Each switch fades in or out across the block, so nothing clicks.
    const auto mixTo = [numSamples] (float& mix, float target, auto&& apply)
    {
        const float step = (target - mix) / (float) numSamples;

        if (mix > 0.0f || target > 0.0f)
            for (int i = 0; i < numSamples; ++i)
                apply (i, mix + step * (float) (i + 1));

        mix = target;
    };

    float* data[2] { channel.bus.getWritePointer (0), channel.bus.getWritePointer (1) };

    mixTo (channel.driveMix, channel.effects[(size_t) Effect::drive] ? 1.0f : 0.0f, [&] (int i, float m)
    {
        for (auto* d : data)
            d[i] += m * (distort (d[i]) - d[i]);
    });

    const float knob = channel.filter.load();
    const float open = knob < 1.0f ? 1.0f : 0.0f;

    if (channel.filterMix <= 0.0f)
    {
        channel.lowPass.reset();
        channel.cutoff = knob;
    }

    const float cutoffFrom = channel.cutoff;
    const auto frequency = [] (float position) { return 80.0f * std::pow (250.0f, position); };   // 80 Hz .. 20 kHz

    mixTo (channel.filterMix, open, [&] (int i, float m)
    {
        if (i % 32 == 0)                 // the knob moves smoothly too
            channel.lowPass.set (frequency (cutoffFrom + (knob - cutoffFrom) * (float) (i + 1) / (float) numSamples),
                                 deviceRate);

        for (int c = 0; c < 2; ++c)
            data[c][i] += m * (channel.lowPass.next (c, data[c][i]) - data[c][i]);
    });

    channel.cutoff = knob;
}

void Engine::mix (juce::AudioBuffer<float>& out, const float* gainAtStart, const float* gainAtEnd) noexcept
{
    const int length = out.getNumSamples();
    const int source = sidechainSource.load();

    master.clear (0, length);
    echoIn.clear (0, length);
    reverbIn.clear (0, length);

    bool echoFed = false, reverbFed = false;

    for (int c = 0; c < maxChannels; ++c)
    {
        auto& channel = channels[(size_t) c];
        applyEffects (channel, length);

        for (int side = 0; side < 2; ++side)
            channel.bus.applyGainRamp (side, 0, length, gainAtStart[c], gainAtEnd[c]);

        const float duck = channel.effects[(size_t) Effect::sidechain] && c != source ? 1.0f : 0.0f;

        if (channel.duckMix > 0.0f || duck > 0.0f)
        {
            const float step = (duck - channel.duckMix) / (float) length;

            for (int side = 0; side < 2; ++side)
            {
                auto* d = channel.bus.getWritePointer (side);

                for (int i = 0; i < length; ++i)
                    d[i] *= 1.0f + (channel.duckMix + step * (float) (i + 1)) * (duckCurve[(size_t) i] - 1.0f);
            }

            channel.duckMix = duck;
        }

        const auto send = [&] (Effect effect, float& level, juce::AudioBuffer<float>& to, bool& fed)
        {
            const float target = channel.effects[(size_t) effect] ? 1.0f : 0.0f;

            if (level > 0.0f || target > 0.0f)
            {
                for (int side = 0; side < 2; ++side)
                    to.addFromWithRamp (side, 0, channel.bus.getReadPointer (side), length, level, target);

                fed = fed || channel.bus.getMagnitude (0, length) > 0.0f;
            }

            level = target;
        };

        send (Effect::echo, channel.echoSend, echoIn, echoFed);
        send (Effect::reverb, channel.reverbSend, reverbIn, reverbFed);

        for (int side = 0; side < 2; ++side)
            master.addFrom (side, 0, channel.bus, side, 0, length);
    }

    // The sends keep running while they ring, and are left alone once silent.
    if (echoFed)
        echoTail = juce::roundToInt (deviceRate * 8.0);

    if (echoTail > 0)
    {
        echo.process (echoIn, master, length, 3.0 * deviceRate * 15.0 / bpm.load());

        if ((echoTail -= length) <= 0)
            echo.reset();
    }

    if (reverbFed)
        reverbTail = juce::roundToInt (deviceRate * 6.0);

    if (reverbTail > 0)
    {
        reverb.processStereo (reverbIn.getWritePointer (0), reverbIn.getWritePointer (1), length);

        for (int side = 0; side < 2; ++side)
            master.addFrom (side, 0, reverbIn, side, 0, length);

        if ((reverbTail -= length) <= 0)
            reverb.reset();
    }

    const float volume = masterVolume.load();
    master.applyGainRamp (0, length, masterGain, volume);
    masterGain = volume;

    // Sounds tried out from the browser are not part of the beat: past the master fader.
    auto& preview = channels[(size_t) previewSlot];

    for (int side = 0; side < 2; ++side)
    {
        preview.bus.applyGainRamp (side, 0, length, gainAtStart[previewSlot], gainAtEnd[previewSlot]);
        master.addFrom (side, 0, preview.bus, side, 0, length);
    }

    // Switching it fades between the two across the block, like every other switch.
    const float limit = limiterOn ? 1.0f : 0.0f;

    if (limit > 0.0f || limiterMix > 0.0f)
    {
        const bool switching = ! juce::exactlyEqual (limit, limiterMix);

        if (switching)
            for (int side = 0; side < 2; ++side)
                beforeLimit.copyFrom (side, 0, master, side, 0, length);

        limiter.process (master, length, (float) (1.0 - std::exp (-1.0 / (deviceRate * 0.08))));

        if (switching)
        {
            const float step = (limit - limiterMix) / (float) length;

            for (int side = 0; side < 2; ++side)
            {
                auto* limited = master.getWritePointer (side);
                const auto* plain = beforeLimit.getReadPointer (side);

                for (int i = 0; i < length; ++i)
                    limited[i] = plain[i] + (limiterMix + step * (float) (i + 1)) * (limited[i] - plain[i]);
            }
        }
    }
    else
    {
        limiter.gain = 1.0f;
    }

    limiterMix = limit;

    for (int side = 0; side < juce::jmin (2, out.getNumChannels()); ++side)
        out.copyFrom (side, 0, master, side, 0, length);
}

void Engine::process (juce::AudioBuffer<float>& out) noexcept
{
    const juce::ScopedNoDenormals noDenormals;
    out.clear();

    // A device may ask for more than it announced; the buffers hold only that much.
    for (int done = 0; done < out.getNumSamples(); done += blockSize)
    {
        juce::AudioBuffer<float> part (out.getArrayOfWritePointers(), out.getNumChannels(), done,
                                       juce::jmin (blockSize, out.getNumSamples() - done));
        processBlock (part);
    }
}

void Engine::processBlock (juce::AudioBuffer<float>& out) noexcept
{
    const int length = out.getNumSamples();

    for (size_t c = 0; c < channels.size(); ++c)
    {
        channels[c].bus.clear (0, length);
        channels[c].midi.clear();

        // An instrument may be sounding without us knowing, so its switches always fade.
        if (! channels[c].player.isBusy() && channels[c].activeSynth == nullptr)
            settle ((int) c);                        // nothing sounding, so nothing to smooth
    }

    takeNewSamples (length);

    const bool nowPlaying = playing.load();

    if (! nowPlaying)
    {
        if (wasPlaying)
        {
            for (auto& channel : channels)
            {
                channel.player.render (channel.bus, 0, length, 1.0f, 0.0f);   // down to silence
                channel.player.stopAll();
                releaseAll (channel, 0);
            }
        }

        playingStep = -1;
        playingBar = -1;
    }

    const bool starting = nowPlaying && ! wasPlaying;
    const auto requested = auditions.exchange (0);

    // Only one preview at a time; pressing Play or "Cisza" ends it.
    const bool silence = silencePreviews.exchange (false);

    if (requested != 0 || starting || silence)
        for (auto& channel : channels)
        {
            channel.player.fadePreviews();
            releaseTried (channel, 0);
        }

    for (size_t c = 0; c < (size_t) maxChannels; ++c)
        if ((requested & (1u << c)) != 0)
        {
            if (channels[c].activeSynth != nullptr)
            {
                const int pitch = auditionPitch[c].load();
                noteOn (channels[c], pitch, 0, 0);
                channels[c].tried[(size_t) (pitch - minPitch)] = juce::roundToInt (deviceRate * 0.4) + 1;
                continue;
            }

            if (channels[c].cutsItself)
                channels[c].player.cut();

            channels[c].player.start (auditionPitch[c].load(), 0, true);
        }

    // Tried-out notes end by themselves.
    for (size_t c = 0; c < (size_t) maxChannels; ++c)
        for (int pitch = minPitch; pitch <= maxPitch; ++pitch)
        {
            auto& left = channels[c].tried[(size_t) (pitch - minPitch)];

            if (left > length)
                left -= length;
            else if (left > 0)
                noteOff (channels[c], pitch, left - 1);
        }

    float gainAtStart[maxChannels + 1], gainAtEnd[maxChannels + 1];

    for (size_t c = 0; c < channels.size(); ++c)
    {
        gainAtStart[c] = channels[c].gain;
        gainAtEnd[c] = targetGain (channels[c]);
    }

    int done = 0;

    if (nowPlaying)
    {
        if (starting)
        {
            clock.reset();
            songBar = startBar;
            barStarted = false;
            barsPlayed = 0;
            finished = false;
            quarters = 0.0;
        }

        clock.setBpm (bpm.load());

        Hit hits[512];
        const int count = clock.advance (length, hits, 512);

        for (int i = 0; i < count; ++i)
        {
            renderChannels (done, hits[i].offset);
            done = hits[i].offset;
            playTick (hits[i].tick, done);
        }
    }

    renderChannels (done, length);
    playInstruments (length, { bpm.load(), nowPlaying, quarters });

    if (nowPlaying)
        quarters += length * bpm.load() / (60.0 * juce::jmax (1.0, deviceRate));

    mix (out, gainAtStart, gainAtEnd);

    for (size_t c = 0; c < channels.size(); ++c)
        channels[c].gain = gainAtEnd[c];

    wasPlaying = nowPlaying;
}
