#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "engine/Engine.h"

/** The bars of the song: a ruler on top and one row per track.
    Left button puts the current pattern, right button removes, dragging continues. */
class PlaylistGrid : public juce::Component
{
public:
    static constexpr int rulerHeight = 22, barWidth = 44;
    static constexpr int rowHeight = 32, tallestRow = 56;          // rows stretch with the panel
    static constexpr int preferredHeight = rulerHeight + Engine::numTracks * rowHeight;
    static constexpr int preferredWidth = Engine::maxBars * barWidth;

    explicit PlaylistGrid (Engine&);

    juce::Rectangle<int> cellBounds (int track, int bar) const;
    void press (juce::Point<int>, bool erase);
    void drag (juce::Point<int>);
    void release()                                   { mode = Mode::none; }
    bool isHeld() const                              { return mode != Mode::none; }   // a button is down on it

    std::function<void()> onEdit;                    // the clips changed

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override  { release(); }

private:
    enum class Mode { none, paint, erase, ruler };

    static int barAt (int x);                        // clamped to the song
    int rowNow() const;
    int trackAt (int y) const;                       // -1 above or below the tracks
    void apply (int track, int bar);

    Engine& engine;
    Mode mode = Mode::none;
    int held = 0;                                    // the pattern being painted
    int lastTrack = 0, lastBar = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PlaylistGrid)
};

/** The playlist panel: a title, the track names and the scrolling bars. */
class PlaylistView : public juce::Component,
                     private juce::Timer
{
public:
    explicit PlaylistView (Engine&);

    PlaylistGrid& grid()                             { return bars; }
    void refresh();                                  // the pattern, the mode or the clips changed
    void follow();                                   // keeps the playing bar in view, unless scrolled away
    void showStart()                                 { viewport.setViewPosition (0, 0); }
    int firstVisibleX() const                        { return viewport.getViewPositionX(); }

    std::function<void()> onEdit;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    Engine& engine;
    PlaylistGrid bars;
    juce::Viewport viewport;
    juce::Label title, hint;
    int followedBar = -1;                            // the bar follow() saw last
    int shownBar = -1, shownStep = -1, shownPattern = 0, shownStart = 0, shownScroll = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PlaylistView)
};
