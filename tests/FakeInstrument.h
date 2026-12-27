#pragma once
#include "engine/Instrument.h"
#include <set>
#include <vector>

/** Writes down the notes it gets, and puts out 0.1 for each one held. */
struct FakeInstrument : Instrument
{
    struct Event { juce::int64 at; bool on; int note; };

    std::vector<Event> events;
    std::set<int> held;
    juce::int64 time = 0;
    double rate = 0.0;
    int block = 0;
    Transport transport;
    juce::MemoryBlock state { "fake", 4 };

    void prepare (double r, int b) override              { rate = r; block = b; }
    juce::MemoryBlock getState() override                { return state; }

    void process (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi, const Transport& now) noexcept override
    {
        transport = now;
        auto next = midi.begin();

        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            for (; next != midi.end() && (*next).samplePosition <= i; ++next)
            {
                const auto message = (*next).getMessage();

                if (message.isNoteOn())
                    held.insert (message.getNoteNumber());
                else if (message.isNoteOff())
                    held.erase (message.getNoteNumber());
                else
                    continue;

                events.push_back ({ time + i, message.isNoteOn(), message.getNoteNumber() });
            }

            for (int side = 0; side < buffer.getNumChannels(); ++side)
                buffer.setSample (side, i, 0.1f * (float) held.size());
        }

        time += buffer.getNumSamples();
    }

    /** "+60@0 -60@6000": every note on and off, in order. */
    juce::String log() const
    {
        juce::StringArray all;

        for (const auto& e : events)
            all.add (juce::String (e.on ? "+" : "-") + juce::String (e.note) + "@" + juce::String (e.at));

        return all.joinIntoString (" ");
    }
};
