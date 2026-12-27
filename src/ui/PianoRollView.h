#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include "engine/Engine.h"

/** The keys and the note grid of one channel, in the current pattern.
    Left: click puts a note (dragging right sets its length), a note can be dragged
    to move it or by its right edge to resize it. Right button erases. */
class PianoGrid : public juce::Component
{
public:
    static constexpr int keysWidth = 56, rowHeight = 18;
    static constexpr int preferredHeight = (Engine::maxPitch - Engine::minPitch + 1) * rowHeight;

    explicit PianoGrid (Engine&);

    void show (int channelSlot, juce::Colour);
    void setTool (NoteType newTool)                  { tool = newTool; }
    NoteType getTool() const                         { return tool; }

    juce::Rectangle<int> cellBounds (int step, int pitch) const;
    void press (juce::Point<int>, bool erase);
    void drag (juce::Point<int>);
    void release()                                   { mode = Mode::none; }

    std::function<void()> onEdit;                    // the notes changed

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override  { release(); }
    void mouseMove (const juce::MouseEvent&) override;

private:
    enum class Mode { none, create, move, resize, erase };

    struct Position
    {
        int step = 0, pitch = 0;
    };

    int stepAt (int x) const;                        // clamped to the grid
    int pitchAt (int y) const;
    bool isInGrid (juce::Point<int>) const;
    bool findNote (juce::Point<int>, Position& start, Note&) const;
    bool isResizeEdge (juce::Point<int>, Position start, const Note&) const;
    void eraseAt (juce::Point<int>);
    void audition (int pitch);
    void changed();

    Engine& engine;
    juce::Colour colour { 0xffffa348 };
    int slot = 0;
    NoteType tool = NoteType::normal;

    Mode mode = Mode::none;
    int heldPattern = 0;                             // the one shown when the mouse went down
    Position held;                                   // the note being made, moved or resized
    int grabbedAt = 0;                               // steps from its start to the mouse
    bool stretched = false;                          // a new note was dragged past its first cell
    juce::Point<int> last, pressedAt;
    bool moved = false;                              // the mouse has really left where it was pressed

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PianoGrid)
};

/** The piano roll panel: a title, the tools and the scrolling grid. */
class PianoRollView : public juce::Component,
                      private juce::Timer
{
public:
    explicit PianoRollView (Engine&);

    void show (int channelSlot, const juce::String& name, juce::Colour);
    int channelSlot() const                          { return slot; }
    PianoGrid& grid()                                { return notes; }

    std::function<void()> onClose;
    std::function<void()> onEdit;
    std::function<void (NoteType)> onToolChosen;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    Engine& engine;
    PianoGrid notes;
    juce::Viewport viewport;
    juce::Label title;
    std::array<juce::TextButton, 5> tools;
    juce::TextButton close;
    int slot = 0;
    bool centre = true;                              // scroll to the middle key at the next layout
    int shownStep = -1, shownPattern = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PianoRollView)
};
