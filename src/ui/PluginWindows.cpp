#include "PluginWindows.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include "Theme.h"

#if JUCE_WINDOWS
 #include <windows.h>
#endif

class PluginWindows::Window : public juce::DocumentWindow
{
public:
    Window (PluginWindows& o, int channel, std::shared_ptr<Instrument> instrument, juce::Component* editor,
            const juce::String& title)
        : DocumentWindow (title, colours::panel, minimiseButton | closeButton, o.onDesktop),
          slot (channel), plugin (std::move (instrument)), owner (o)
    {
        const auto* processorEditor = dynamic_cast<juce::AudioProcessorEditor*> (editor);
        setUsingNativeTitleBar (o.onDesktop);
        setContentOwned (editor, true);
        setResizable (processorEditor != nullptr && processorEditor->isResizable(), false);
    }

    ~Window() override
    {
        clearContentComponent();                   // the editor goes while its plugin is still there
    }

    void closeButtonPressed() override             { owner.close (this); }   // deletes this

    const int slot;
    const std::shared_ptr<Instrument> plugin;

private:
    PluginWindows& owner;
};

PluginWindows::PluginWindows (Engine& e, bool desktop) : engine (e), onDesktop (desktop) {}
PluginWindows::~PluginWindows() = default;

bool PluginWindows::open (int slot, const juce::String& title, juce::Component* above)
{
    sync();
    const auto plugin = engine.getInstrument (slot);

    if (plugin == nullptr)
        return false;

    for (auto& window : windows)
        if (window->slot == slot)
        {
            window->setMinimised (false);
            window->toFront (true);
            return true;
        }

    auto* editor = plugin->createEditor();

    if (editor == nullptr)
        return false;

    auto window = std::make_unique<Window> (*this, slot, plugin, editor, title);

    if (onDesktop)
    {
        window->centreAroundComponent (above, window->getWidth(), window->getHeight());
        window->setVisible (true);

       #if JUCE_WINDOWS
        // Owned by the program's window: stays above it, as in FL Studio, but not above other programs.
        if (auto* peer = window->getPeer())
            if (above != nullptr && above->getPeer() != nullptr)
                SetWindowLongPtr ((HWND) peer->getNativeHandle(), GWLP_HWNDPARENT,
                                  (LONG_PTR) above->getPeer()->getNativeHandle());
       #endif

        window->toFront (true);
    }

    windows.push_back (std::move (window));
    return true;
}

void PluginWindows::sync()
{
    std::erase_if (windows, [this] (const auto& window) { return engine.getInstrument (window->slot) != window->plugin; });
}

void PluginWindows::closeAll()
{
    windows.clear();
}

void PluginWindows::close (Window* window)
{
    std::erase_if (windows, [window] (const auto& each) { return each.get() == window; });
}
