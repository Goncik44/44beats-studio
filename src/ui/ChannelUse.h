#pragma once
#include "model/ChannelList.h"
#include "Text.h"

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

inline juce::String pluginName (const ChannelStrip& strip)
{
    const auto xml = juce::parseXML (strip.plugin);
    return xml != nullptr ? xml->getStringAttribute ("name") : utf8 ("wtyczka");
}

/** Names of the channels an export cannot play: their plugin is not there. */
inline juce::StringArray leftOutOfExport (const Engine& engine, const ChannelList& channels)
{
    juce::StringArray names;

    for (const auto& strip : channels.strips())
        if (holds (engine, strip) == Holds::missingPlugin)
            names.add (strip.name);

    return names;
}
