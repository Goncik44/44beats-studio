#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "engine/Engine.h"

/** How the five channels of the rack look and start out. */
struct ChannelInfo
{
    const char* name;          // UTF-8
    juce::Colour colour;
    int volume;                // percent
    bool cutsItself;
};

inline const ChannelInfo& channelInfo (int channel)
{
    static const ChannelInfo all[Engine::defaultChannels] = {
        { "Kick",    juce::Colour (0xffff8f5e), 80, false },
        { "Clap",    juce::Colour (0xfff072a8), 70, false },
        { "Hi-hat",  juce::Colour (0xfff5c95a), 50, false },
        { "808",     juce::Colour (0xff4fbdf0), 75, true },
        { "Melodia", juce::Colour (0xffa98cf0), 55, false },
    };

    return all[juce::jlimit (0, Engine::defaultChannels - 1, channel)];
}

inline juce::Colour patternColour (int pattern)
{
    static const juce::Colour all[Engine::numPatterns] = { juce::Colour (0xff55d39a), juce::Colour (0xff4fbdf0),
                                                           juce::Colour (0xffa98cf0), juce::Colour (0xfff072a8) };
    return all[juce::jlimit (0, Engine::numPatterns - 1, pattern)];
}
