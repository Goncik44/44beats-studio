#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>
#include <vector>
#include "engine/Engine.h"
#include "model/ChannelList.h"

/** The mixer panel: a master strip, then one strip per channel with a fader,
    a filter knob and the effect switches. Settings live in the engine. */
class MixerView : public juce::Component
{
public:
    static constexpr int stripWidth = 76;

    MixerView (Engine&, ChannelList&);
    ~MixerView() override;

    void rebuild();                              // after channels were added, removed or replaced
    void sync();                                 // the controls show what the engine has

    int numStrips() const                        { return (int) strips.size(); }   // without the master
    juce::Slider& fader (int index);
    juce::Slider& filter (int index);
    juce::Button& effect (int index, Effect);
    juce::Slider& masterFader();
    juce::Button& limiter();

    std::function<void()> onEdit;                // a setting was changed here

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Strip;

    void edited();

    Engine& engine;
    ChannelList& list;
    juce::Label title, hint;
    juce::Viewport viewport;
    juce::Component row;                         // all the strips, scrolled sideways
    std::unique_ptr<Strip> master;
    std::vector<std::unique_ptr<Strip>> strips;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixerView)
};
