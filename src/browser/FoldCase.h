#pragma once
#include <juce_core/juce_core.h>

/** Lower case for searching. JUCE's own leaves Polish capitals as they are on Windows. */
inline juce::String foldCase (const juce::String& text)
{
    const auto capitals = juce::String::fromUTF8 ("\xc4\x84\xc4\x86\xc4\x98\xc5\x81\xc5\x83\xc3\x93\xc5\x9a\xc5\xb9\xc5\xbb");
    const auto smalls = juce::String::fromUTF8 ("\xc4\x85\xc4\x87\xc4\x99\xc5\x82\xc5\x84\xc3\xb3\xc5\x9b\xc5\xba\xc5\xbc");
    auto folded = text.toLowerCase();

    for (int i = 0; i < capitals.length(); ++i)
        folded = folded.replaceCharacter (capitals[i], smalls[i]);

    return folded;
}
