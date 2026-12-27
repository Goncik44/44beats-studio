#pragma once
#include <juce_core/juce_core.h>
#include <functional>
#include <vector>
#include "browser/SoundLibrary.h"
#include "model/ChannelList.h"

/** What the program lends to whoever controls it over MCP. */
struct McpHost
{
    Engine& engine;
    ChannelList& channels;
    std::function<const std::vector<SoundFile>&()> sounds;          // the scanned library
    std::function<juce::Result (const juce::File&)> exportWav;
    std::function<juce::File()> exportFolder;
    std::function<void()> changed;                                  // show what is there now
    std::function<void (int slot)> forgetPending = {};              // a sound still loading must not land on it
};

/** One MCP message in, its answer out; empty for a notification. Window thread. */
juce::String handleMcp (const juce::String& message, McpHost&);
