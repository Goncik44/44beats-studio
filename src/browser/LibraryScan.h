#pragma once
#include <juce_core/juce_core.h>
#include "SoundLibrary.h"

/** Runs scanSounds on its own thread. The window starts it and picks the list up
    later with take(). Starting again throws the older scan away. */
class LibraryScan : private juce::Thread
{
public:
    LibraryScan();
    ~LibraryScan() override;

    void start (juce::Array<juce::File> folders);
    bool take (std::vector<SoundFile>& out);        // true once per finished scan
    bool isBusy() const;                            // still scanning, or a list not yet taken

private:
    void run() override;

    juce::CriticalSection lock;
    juce::Array<juce::File> roots;
    std::vector<SoundFile> result;
    int asked = 0, finished = 0, taken = 0;         // scan numbers
};
