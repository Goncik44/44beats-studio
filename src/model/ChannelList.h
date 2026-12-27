#pragma once
#include <juce_core/juce_core.h>
#include <vector>
#include "engine/Engine.h"

/** One channel of the rack as the user sees it. */
struct ChannelStrip
{
    int slot = 0;                  // where its notes and sound live in the engine
    juce::String name;
    juce::uint32 colour = 0;       // ARGB
    int defaultVolume = 70;        // percent
    bool namedBySound = false;     // added by the user: takes its sound's name
    juce::File sound;
    juce::String plugin;           // what a plugin channel needs to load it again; empty for a sound
    juce::MemoryBlock pluginState; // its stored settings, used while it is not loaded
};

/** The channels in the order they are shown. Adding and removing keeps the engine in step. */
class ChannelList
{
public:
    explicit ChannelList (Engine&);                     // the five starting channels

    const std::vector<ChannelStrip>& strips() const     { return all; }
    int size() const                                    { return (int) all.size(); }
    const ChannelStrip& operator[] (int index) const    { return all[(size_t) index]; }

    int add();                                          // index of the new channel, -1 when full
    bool remove (int index);                            // false for the only channel left
    void setSound (int index, const juce::File&);
    void setPlugin (int index, std::shared_ptr<Instrument>, const juce::String& description, const juce::String& name);
    void reset();                                       // back to the five starting channels
    void replace (std::vector<ChannelStrip>);           // an opened project's channels, all empty
    void restore (std::vector<ChannelStrip>);           // as they were (undo); what stays is left alone
    int indexOfSlot (int slot) const;                   // -1 when no channel uses it

private:
    void followTop();                                   // the sidechain source is the top channel

    Engine& engine;
    std::vector<ChannelStrip> all;
};
