#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <deque>
#include <map>
#include "SampleLoader.h"

/** Loads samples on its own thread, so the window never waits for the disk.
    The window asks with request() and picks the results up later with take().
    A newer request for the same target replaces the older one. */
class BackgroundLoader : private juce::Thread
{
public:
    struct Loaded
    {
        int target = 0;
        juce::File file;
        std::shared_ptr<const Sample> sample;        // null when it failed
        juce::Result result = juce::Result::ok();
    };

    BackgroundLoader();
    ~BackgroundLoader() override;

    void request (int target, const juce::File& file);
    void cancel (int target);                        // nothing for this target will arrive
    bool take (Loaded& out);                         // false when nothing is ready
    bool isBusy() const;                             // something still to load or to take

private:
    void run() override;

    juce::CriticalSection lock;
    std::map<int, juce::File> wanted;                // the newest file asked for per target
    std::deque<int> queue;                           // targets waiting, oldest first
    std::deque<Loaded> done;
    int working = 0;                                 // 1 while a file is being read
    int workingTarget = 0;
};
