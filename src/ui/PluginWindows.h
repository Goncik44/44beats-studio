#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>
#include <vector>
#include "engine/Engine.h"

/** The plugins' own windows, one per channel. A window holds on to its plugin,
    so the plugin outlives it even when the channel lets go. */
class PluginWindows
{
public:
    explicit PluginWindows (Engine&, bool onDesktop = true);   // tests keep them off the screen
    ~PluginWindows();

    /** Opens the channel's plugin window, or brings it forward. False when there is none to show. */
    bool open (int slot, const juce::String& title, juce::Component* above = nullptr);

    void sync();                              // closes windows whose plugin left its channel
    void closeAll();
    int count() const                         { return (int) windows.size(); }

private:
    class Window;

    void close (Window*);

    Engine& engine;
    const bool onDesktop;
    std::vector<std::unique_ptr<Window>> windows;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginWindows)
};
