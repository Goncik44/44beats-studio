#pragma once
#include <juce_core/juce_core.h>
#include <functional>
#include <vector>

struct SoundFile
{
    juce::File file;
    juce::String folder;    // "Pack/Kicks", starting with the name of the scanned folder
    juce::String name;      // without the extension
    juce::String key;       // lower case folder and name, what the search looks in
};

/** All sound files under the given folders. Slow: call it on a background thread.
    Stops early, returning nothing, once shouldStop says so. */
std::vector<SoundFile> scanSounds (const juce::Array<juce::File>& roots,
                                   const std::function<bool()>& shouldStop);
