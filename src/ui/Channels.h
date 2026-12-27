#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "engine/Engine.h"

inline juce::Colour patternColour (int pattern)
{
    static const juce::Colour all[Engine::numPatterns] = { juce::Colour (0xff55d39a), juce::Colour (0xff4fbdf0),
                                                           juce::Colour (0xffa98cf0), juce::Colour (0xfff072a8) };
    return all[juce::jlimit (0, Engine::numPatterns - 1, pattern)];
}
