#pragma once
#include "model/ChannelList.h"

/** What a channel holds. A missing plugin still has its settings, which must not be lost by accident. */
enum class Holds { nothing, sound, plugin, missingPlugin };

inline Holds holds (const Engine& engine, const ChannelStrip& strip)
{
    if (engine.getInstrument (strip.slot) != nullptr)
        return Holds::plugin;

    if (strip.plugin.isNotEmpty())
        return Holds::missingPlugin;

    return engine.hasSample (strip.slot) || strip.sound != juce::File() ? Holds::sound : Holds::nothing;
}
