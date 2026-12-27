#include "LibraryScan.h"

LibraryScan::LibraryScan() : juce::Thread ("sound folder scan")
{
    startThread();
}

LibraryScan::~LibraryScan()
{
    stopThread (4000);          // the scan looks for this between files
}

void LibraryScan::start (juce::Array<juce::File> folders)
{
    {
        const juce::ScopedLock sl (lock);
        roots = std::move (folders);
        ++asked;
    }

    notify();
}

bool LibraryScan::take (SoundIndex& out)
{
    const juce::ScopedLock sl (lock);

    if (finished != asked || taken == finished)
        return false;

    taken = finished;
    out = std::move (result);
    return true;
}

bool LibraryScan::isBusy() const
{
    const juce::ScopedLock sl (lock);
    return taken != asked;
}

void LibraryScan::run()
{
    while (! threadShouldExit())
    {
        juce::Array<juce::File> folders;
        int number = 0;

        {
            const juce::ScopedLock sl (lock);

            if (finished != asked)
            {
                folders = roots;
                number = asked;
            }
        }

        if (number == 0)
        {
            wait (-1);
            continue;
        }

        auto found = scanSounds (folders, [this, number]
        {
            const juce::ScopedLock sl (lock);
            return threadShouldExit() || number != asked;
        });

        auto index = indexSounds (std::move (found));      // the slow sorting stays on this thread

        const juce::ScopedLock sl (lock);

        if (number == asked)
        {
            result = std::move (index);
            finished = number;
        }
    }
}
