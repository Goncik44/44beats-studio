#pragma once
#include <juce_core/juce_core.h>

/** Polish text in the sources is UTF-8; juce::String needs to be told. */
inline juce::String utf8 (const char* text)  { return juce::String::fromUTF8 (text); }
