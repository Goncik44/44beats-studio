#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include "engine/Engine.h"

/** The sounds the rack starts with, taken from the drum packs folder.
    A channel with nothing to start with gets an empty File. */
std::array<juce::File, Engine::defaultChannels> defaultKit (const juce::File& drumkits);
