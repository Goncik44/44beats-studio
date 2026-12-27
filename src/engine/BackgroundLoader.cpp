#include "BackgroundLoader.h"
#include <algorithm>

BackgroundLoader::BackgroundLoader() : juce::Thread ("sample loader")
{
    startThread();
}

BackgroundLoader::~BackgroundLoader()
{
    stopThread (4000);
}

void BackgroundLoader::request (int target, const juce::File& file)
{
    {
        const juce::ScopedLock sl (lock);
        const bool queued = std::find (queue.begin(), queue.end(), target) != queue.end();
        const bool sameAsWanted = wanted.count (target) > 0 && wanted[target] == file;

        if (sameAsWanted && (queued || (working == 1 && workingTarget == target)))
            return;

        wanted[target] = file;
        std::erase_if (done, [target] (const Loaded& item) { return item.target == target; });

        if (! queued)
            queue.push_back (target);
    }

    notify();
}

void BackgroundLoader::cancel (int target)
{
    const juce::ScopedLock sl (lock);
    wanted.erase (target);                           // a file being read now no longer matches
    std::erase (queue, target);
    std::erase_if (done, [target] (const Loaded& item) { return item.target == target; });
}

bool BackgroundLoader::take (Loaded& out)
{
    const juce::ScopedLock sl (lock);

    if (done.empty())
        return false;

    out = std::move (done.front());
    done.pop_front();
    return true;
}

bool BackgroundLoader::isBusy() const
{
    const juce::ScopedLock sl (lock);
    return working != 0 || ! queue.empty() || ! done.empty();
}

void BackgroundLoader::run()
{
    while (! threadShouldExit())
    {
        Loaded item;

        {
            const juce::ScopedLock sl (lock);

            if (! queue.empty())
            {
                item.target = queue.front();
                queue.pop_front();
                item.file = wanted[item.target];
                working = 1;
                workingTarget = item.target;
            }
        }

        if (item.file == juce::File())
        {
            wait (-1);
            continue;
        }

        item.result = loadSample (item.file, item.sample);

        const juce::ScopedLock sl (lock);
        working = 0;

        // Thrown away when something newer was asked for in the meantime.
        if (wanted[item.target] == item.file && std::find (queue.begin(), queue.end(), item.target) == queue.end())
            done.push_back (std::move (item));
    }
}
