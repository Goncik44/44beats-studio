#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <memory>
#include "engine/Engine.h"

/** The channel rack: per channel a mute light, a name, a volume knob and sixteen steps.
    Left button puts steps, right button removes them, dragging continues. The steps
    and settings are read from and written to the engine. */
class RackView : public juce::Component,
                 public juce::DragAndDropTarget,
                 private juce::Timer
{
public:
    static constexpr int rowHeight = 36;
    static constexpr int preferredHeight = Engine::defaultChannels * rowHeight;

    explicit RackView (Engine&);
    ~RackView() override;

    juce::Rectangle<int> cellBounds (int channel, int step) const;
    void paintAt (juce::Point<int> point, bool erase);
    void drag (juce::Point<int> from, juce::Point<int> to, bool erase);
    int selectedChannel() const                              { return selected; }
    void refresh();                                          // follows the playing step
    void syncControls();                                     // knobs and lights follow the engine

    std::function<void (int channel)> onChannelChosen;
    std::function<void (int channel, const juce::File&)> onFileDropped;

    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragMove (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;
    std::function<void (int channel)> onSilentChannel;       // a step was put where there is no sound

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

private:
    class MuteLight;
    class NameButton;

    struct Row
    {
        std::unique_ptr<MuteLight> mute;
        std::unique_ptr<NameButton> name;
        std::unique_ptr<juce::Slider> volume;
    };

    void timerCallback() override                            { refresh(); }
    void choose (int channel);

    Engine& engine;
    std::array<Row, Engine::defaultChannels> rows;
    int selected = 0;
    int shownStep = -1, shownPattern = 0;
    int dropRow = -1;                                        // where a dragged sound would land
    juce::Point<int> lastDrag;
    bool painting = false, erasing = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RackView)
};
