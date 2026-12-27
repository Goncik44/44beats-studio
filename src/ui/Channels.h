#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "engine/Engine.h"

inline juce::Colour patternColour (int pattern)
{
    static const juce::Colour all[Engine::numPatterns] = { juce::Colour (0xff55d39a), juce::Colour (0xff4fbdf0),
                                                           juce::Colour (0xffa98cf0), juce::Colour (0xfff072a8),
                                                           juce::Colour (0xfff5c95a), juce::Colour (0xffff8f5e),
                                                           juce::Colour (0xff5ed7d0), juce::Colour (0xffb9c2d0) };
    return all[juce::jlimit (0, Engine::numPatterns - 1, pattern)];
}
