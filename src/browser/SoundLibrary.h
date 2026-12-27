#pragma once
#include <juce_core/juce_core.h>
#include <functional>
#include <map>
#include <vector>

struct SoundFile
{
    juce::File file;
    juce::String folder;    // "Pack/Kicks", starting with the name of the scanned folder
    juce::String name;      // without the extension
    juce::String key;       // lower case folder and name, what the search looks in
    juce::File root;        // the scanned folder it was found under
};

struct NaturalOrder         // "Kick 2" before "Kick 10"
{
    bool operator() (const juce::String& a, const juce::String& b) const   { return a.compareNatural (b) < 0; }
};

struct SoundFolder
{
    std::map<juce::String, SoundFolder, NaturalOrder> folders;
    std::vector<int> files;                                  // indexes into SoundIndex::sounds
};

/** The scanned sounds, sorted and arranged as a tree. Building it is slow for big libraries. */
struct SoundIndex
{
    std::vector<SoundFile> sounds;                           // sorted by folder, then name
    SoundFolder tree;
    std::map<juce::String, juce::File> roots;                // top folder name -> where it is
};

SoundIndex indexSounds (std::vector<SoundFile> sounds);

/** All sound files under the given folders. Slow: call it on a background thread.
    Stops early, returning nothing, once shouldStop says so. */
std::vector<SoundFile> scanSounds (const juce::Array<juce::File>& roots,
                                   const std::function<bool()>& shouldStop);
