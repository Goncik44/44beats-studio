#include "History.h"

namespace
{
    constexpr Effect effectOrder[] = { Effect::drive, Effect::reverb, Effect::echo, Effect::sidechain };

    bool sameStrip (const ChannelStrip& a, const ChannelStrip& b)
    {
        return a.slot == b.slot && a.name == b.name && a.colour == b.colour && a.sound == b.sound
               && a.plugin == b.plugin && a.pluginState == b.pluginState;
    }
}

History::History (Engine& e, ChannelList& c) : engine (e), channels (c)
{
    reset();
}

bool History::State::sameAs (const State& other) const
{
    return std::equal (strips.begin(), strips.end(), other.strips.begin(), other.strips.end(), sameStrip)
           && mix == other.mix && instruments == other.instruments && notes == other.notes && clips == other.clips
           && tempo == other.tempo && master == other.master && limiter == other.limiter;
}

History::State History::take() const
{
    State state;
    state.strips = channels.strips();

    for (const auto& strip : state.strips)
    {
        const int slot = strip.slot;
        Mix mix { engine.getVolume (slot), engine.getFilter (slot), engine.isMuted (slot), engine.getCutsItself (slot), {} };

        for (size_t i = 0; i < mix.effects.size(); ++i)
            mix.effects[i] = engine.hasEffect (slot, effectOrder[i]);

        state.mix.push_back (mix);
        state.samples.push_back (engine.getSample (slot));
        state.instruments.push_back (engine.getInstrument (slot));

        for (int p = 0; p < Engine::numPatterns; ++p)
            for (int step = 0; step < Engine::numSteps; ++step)
                for (int pitch = Engine::minPitch; pitch <= Engine::maxPitch; ++pitch)
                    if (const auto note = engine.getNote (p, slot, step, pitch))
                        state.notes.push_back ({ p, slot, step, pitch, note->length, (int) note->type });
    }

    for (int track = 0; track < Engine::numTracks; ++track)
        for (int bar = 0; bar < Engine::maxBars; ++bar)
            if (const auto clip = engine.getClip (track, bar))
                state.clips.push_back ({ track, bar, *clip });

    state.tempo = engine.getBpm();
    state.master = engine.getMasterVolume();
    state.limiter = engine.getLimiter();
    return state;
}

void History::put (const State& state)
{
    channels.restore (state.strips);

    for (size_t i = 0; i < state.strips.size(); ++i)
    {
        const int slot = state.strips[i].slot;
        const auto& mix = state.mix[i];

        if (state.instruments[i] != nullptr)
        {
            engine.setInstrument (slot, state.instruments[i]);
        }
        else
        {
            engine.setInstrument (slot, nullptr);

            if (engine.getSample (slot) != state.samples[i])
                engine.setSample (slot, state.samples[i]);
        }

        engine.setVolume (slot, mix.volume);
        engine.setFilter (slot, mix.filter);
        engine.setMuted (slot, mix.muted);
        engine.setCutsItself (slot, mix.cuts);

        for (size_t e = 0; e < mix.effects.size(); ++e)
            engine.setEffect (slot, effectOrder[e], mix.effects[e]);

        // Only what differs is touched, so notes that stay are not interrupted.
        for (int p = 0; p < Engine::numPatterns; ++p)
            for (int step = 0; step < Engine::numSteps; ++step)
                for (int pitch = Engine::minPitch; pitch <= Engine::maxPitch; ++pitch)
                {
                    const std::array<int, 4> here { p, slot, step, pitch };
                    const auto found = std::find_if (state.notes.begin(), state.notes.end(), [&here] (const auto& n)
                    {
                        return std::equal (here.begin(), here.end(), n.begin());
                    });

                    if (found == state.notes.end())
                        engine.removeNote (p, slot, step, pitch);
                    else
                        engine.setNote (p, slot, step, pitch, { (*found)[4], (NoteType) (*found)[5] });
                }
    }

    for (int track = 0; track < Engine::numTracks; ++track)
        for (int bar = 0; bar < Engine::maxBars; ++bar)
            engine.removeClip (track, bar);

    for (const auto& clip : state.clips)
        engine.setClip (clip[0], clip[1], clip[2]);

    engine.setBpm (state.tempo);
    engine.setMasterVolume (state.master);
    engine.setLimiter (state.limiter);
}

void History::reset()
{
    past.clear();
    future.clear();
    present = take();
}

void History::commit()
{
    auto now = take();

    if (! now.sameAs (present))
    {
        past.push_back (std::move (present));

        if ((int) past.size() > longest)
            past.pop_front();

        future.clear();
    }

    present = std::move (now);          // also picks up sounds that have finished loading
}

bool History::undo()
{
    commit();

    if (past.empty())
        return false;

    future.push_back (std::move (present));
    present = std::move (past.back());
    past.pop_back();
    put (present);
    return true;
}

bool History::redo()
{
    commit();

    if (future.empty())
        return false;

    past.push_back (std::move (present));
    present = std::move (future.back());
    future.pop_back();
    put (present);
    return true;
}

std::vector<int> History::waitingForSound() const
{
    std::vector<int> waiting;

    for (int i = 0; i < channels.size(); ++i)
        if (channels[i].sound != juce::File() && ! engine.hasSample (channels[i].slot))
            waiting.push_back (i);

    return waiting;
}
