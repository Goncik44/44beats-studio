#include "Engine.h"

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
    juce::ignoreUnused (maxBlock);

    const juce::ScopedLock lock (controlLock);
    deviceRate = sampleRate;
    clock.prepare (sampleRate);
    channels[(size_t) previewSlot].source = nullptr;       // an old preview must not replay

    for (auto& channel : channels)
    {
        channel.player.reset (juce::roundToInt (sampleRate * 0.005));
        publish (channel);
    }
}

void Engine::setSample (int channel, std::shared_ptr<const Sample> sample)
{
    if (! isChannel (channel))
        return;

    const juce::ScopedLock lock (controlLock);
    channels[(size_t) channel].source = std::move (sample);
    publish (channels[(size_t) channel]);
}

bool Engine::hasSample (int channel) const
{
    const juce::ScopedLock lock (controlLock);
    return isChannel (channel) && channels[(size_t) channel].source != nullptr;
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
    setVolume (channel, 0.8f);
    setMuted (channel, false);
    setCutsItself (channel, false);
}

void Engine::setPattern (int newPattern) noexcept
{
    if (newPattern >= 0 && newPattern < numPatterns)
        pattern = newPattern;
}

bool Engine::patternIsAudible() const
{
    for (int c = 0; c < maxChannels; ++c)
        if (hasSample (c) && hasNotes (pattern.load(), c))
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

void Engine::takeNewSamples (juce::AudioBuffer<float>& out) noexcept
{
    if (! swapLock.tryEnter())
        return;

    for (auto& channel : channels)
    {
        if (! channel.hasPending)
            continue;

        channel.player.render (out, 0, out.getNumSamples(), channel.gain, 0.0f);   // the old sound fades out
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
            return 0;                       // the slide belongs to the note starting with it

        ticks = juce::jmax (ticks, juce::jmax (1, note->length) * Clock::ticksPerStep);
    }

    return ticks;
}

void Engine::playTick (int tick) noexcept
{
    const int step = tick / Clock::ticksPerStep;
    const bool onTheStep = tick % Clock::ticksPerStep == 0;
    const int patternIndex = pattern.load();

    if (onTheStep)
        playingStep = step;

    for (int c = 0; c < maxChannels; ++c)
    {
        auto& channel = channels[(size_t) c];
        auto& player = channel.player;

        // A note ending exactly where a slide starts is still there to be bent.
        if (onTheStep)
            if (const int ticks = slideTicksAt (patternIndex, c, step); ticks > 0)
                player.hold (ticks + 1);                   // one for the tick below

        player.tick();                                     // notes with a length run out

        if (player.sample == nullptr)
            continue;

        bool cut = false;                                  // notes starting together do not cut each other

        const auto hit = [&] (int pitch, int gate)
        {
            if (channel.cutsItself && ! cut)
                player.cut();

            cut = true;
            player.start (pitch, gate);
        };

        // Notes starting here, and rolls still running since an earlier step.
        for (int from = 0; from <= step; ++from)
            for (int pitch = minPitch; pitch <= maxPitch; ++pitch)
            {
                const auto note = unpack (notes[cellIndex (patternIndex, c, from, pitch)].load (std::memory_order_relaxed));

                if (! note.has_value())
                    continue;

                if (note->type == NoteType::normal)
                {
                    if (from == step && onTheStep)
                        hit (pitch, note->length * Clock::ticksPerStep);
                }
                else if (note->type != NoteType::slide)
                {
                    const int hitsPerStep = (int) note->type - (int) NoteType::roll2 + 2;
                    const int every = Clock::ticksPerStep / hitsPerStep;
                    const int end = (from + juce::jmax (1, note->length)) * Clock::ticksPerStep;

                    if (tick < end && (tick - from * Clock::ticksPerStep) % every == 0)
                        hit (pitch, note->length == 0 ? 0 : end - tick);
                }
            }

        if (! onTheStep)
            continue;

        // Slides come last, so one placed with a note bends that note.
        for (int pitch = minPitch; pitch <= maxPitch; ++pitch)
        {
            const auto note = unpack (notes[cellIndex (patternIndex, c, step, pitch)].load (std::memory_order_relaxed));

            if (! note.has_value() || note->type != NoteType::slide)
                continue;

            const int ticks = juce::jmax (1, note->length) * Clock::ticksPerStep;

            if (! player.slide (pitch, ticks, juce::roundToInt (ticks * clock.samplesPerTick())))
                hit (pitch, note->length * Clock::ticksPerStep);
        }
    }
}

void Engine::renderChannels (juce::AudioBuffer<float>& out, int from, int to,
                             const float* gainAtStart, const float* gainAtEnd) noexcept
{
    const auto length = (float) juce::jmax (1, out.getNumSamples());

    for (size_t c = 0; c < channels.size(); ++c)
    {
        // The volume moves smoothly across the whole block, however it is cut up.
        const auto at = [&] (int sample)
        {
            return gainAtStart[c] + (gainAtEnd[c] - gainAtStart[c]) * ((float) sample / length);
        };

        channels[c].player.render (out, from, to - from, at (from), at (to));
    }
}

void Engine::process (juce::AudioBuffer<float>& out) noexcept
{
    out.clear();
    takeNewSamples (out);

    for (auto& channel : channels)
        if (! channel.player.isBusy())
            channel.gain = targetGain (channel);     // nothing sounding, so nothing to smooth

    const bool nowPlaying = playing.load();

    if (! nowPlaying)
    {
        if (wasPlaying)
        {
            for (auto& channel : channels)
            {
                channel.player.render (out, 0, out.getNumSamples(), channel.gain, 0.0f);   // down to silence
                channel.player.stopAll();
            }
        }

        playingStep = -1;
    }

    const bool starting = nowPlaying && ! wasPlaying;
    const auto requested = auditions.exchange (0);

    // Only one preview at a time; pressing Play or "Cisza" ends it.
    const bool silence = silencePreviews.exchange (false);

    if (requested != 0 || starting || silence)
        for (auto& channel : channels)
            channel.player.fadePreviews();

    for (size_t c = 0; c < (size_t) maxChannels; ++c)
        if ((requested & (1u << c)) != 0)
        {
            if (channels[c].cutsItself)
                channels[c].player.cut();

            channels[c].player.start (auditionPitch[c].load(), 0, true);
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
            clock.reset();

        clock.setBpm (bpm.load());

        Hit hits[512];
        const int count = clock.advance (out.getNumSamples(), hits, 512);

        for (int i = 0; i < count; ++i)
        {
            renderChannels (out, done, hits[i].offset, gainAtStart, gainAtEnd);
            done = hits[i].offset;
            playTick (hits[i].tick);
        }
    }

    renderChannels (out, done, out.getNumSamples(), gainAtStart, gainAtEnd);

    for (size_t c = 0; c < channels.size(); ++c)
        channels[c].gain = gainAtEnd[c];

    wasPlaying = nowPlaying;
}
