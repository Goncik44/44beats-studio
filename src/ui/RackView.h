#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>
#include <vector>
#include "engine/Engine.h"
#include "model/ChannelList.h"

/** The channel rack: per channel a mute light, a name, a volume knob and sixteen steps,
    and a last row that adds a channel. Left button puts steps, right button removes
    them, dragging continues. Notes and settings live in the engine. */
class RackView : public juce::Component,
                 public juce::DragAndDropTarget,
                 private juce::Timer
{
public:
    static constexpr int rowHeight = 36;

    RackView (Engine&, ChannelList&);
    ~RackView() override;

    int preferredHeight() const                              { return (list.size() + 1) * rowHeight; }
    void rebuild();                                          // after channels were added or removed

    juce::Rectangle<int> cellBounds (int index, int step) const;
    void paintAt (juce::Point<int> point, bool erase);
    void drag (juce::Point<int> from, juce::Point<int> to, bool erase);
    int selectedChannel() const                              { return selected; }   // index in the list
    void select (int index);
    void refresh();                                          // follows the playing step
    void syncControls();                                     // knobs and lights follow the engine

    std::function<void (int index)> onChannelChosen;
    std::function<void (int index, const juce::File&)> onFileDropped;   // index == size: a new channel
    std::function<void (int index)> onSilentChannel;         // a step was put where there is no sound
    std::function<void()> onAddChannel;
    std::function<void (int index)> onRemoveChannel;
    std::function<void()> onEdit;                            // steps were put or removed

    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragMove (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;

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
    void choose (int index);
    static void nameVolume (juce::Slider&);                  // the knob says its value
    void showMenu (int index);
    int dropTarget (juce::Point<int>) const;                 // row a sound would land on, -1 for none
    void paintNotes (juce::Graphics&, int index, int step, juce::Rectangle<float> cell) const;

    Engine& engine;
    ChannelList& list;
    std::vector<Row> rows;
    juce::TextButton addButton;
    int selected = 0, selectedSlot = 0;                      // the slot keeps it on the same channel
    int shownStep = -1, shownPattern = 0;
    int dropRow = -1;                                        // where a dragged sound would land
    juce::Point<int> lastDrag;
    bool painting = false, erasing = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RackView)
};
