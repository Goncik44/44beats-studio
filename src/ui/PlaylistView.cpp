#include "PlaylistView.h"
#include "Channels.h"
#include "Theme.h"
#include "Text.h"

namespace
{
    constexpr int headerHeight = 36;
    constexpr int namesWidth = 76;
}

//==============================================================================
PlaylistGrid::PlaylistGrid (Engine& e) : engine (e) {}

juce::Rectangle<int> PlaylistGrid::cellBounds (int track, int bar) const
{
    return { bar * barWidth, rulerHeight + track * rowNow(), barWidth, rowNow() };
}

int PlaylistGrid::rowNow() const
{
    return juce::jlimit (rowHeight, tallestRow, (getHeight() - rulerHeight) / Engine::numTracks);
}

int PlaylistGrid::barAt (int x)      { return juce::jlimit (0, Engine::maxBars - 1, x / barWidth); }

int PlaylistGrid::trackAt (int y) const
{
    return y >= rulerHeight && y < rulerHeight + Engine::numTracks * rowNow() ? (y - rulerHeight) / rowNow() : -1;
}

void PlaylistGrid::apply (int track, int bar)
{
    const auto current = engine.getClip (track, bar);

    if (mode == Mode::paint && current != held)
        engine.setClip (track, bar, held);
    else if (mode == Mode::erase && current.has_value())
        engine.removeClip (track, bar);
    else
        return;

    repaint();

    if (onEdit != nullptr)
        onEdit();
}

void PlaylistGrid::press (juce::Point<int> point, bool erase)
{
    mode = Mode::none;

    if (point.x < 0 || point.x >= preferredWidth || point.y < 0
        || (point.y >= rulerHeight && trackAt (point.y) < 0))
        return;

    if (point.y < rulerHeight)
    {
        mode = Mode::ruler;
        engine.setStartBar (barAt (point.x));
        repaint();
        return;
    }

    mode = erase ? Mode::erase : Mode::paint;
    held = engine.getPattern();
    lastTrack = trackAt (point.y);
    lastBar = barAt (point.x);
    apply (lastTrack, lastBar);
}

void PlaylistGrid::drag (juce::Point<int> point)
{
    if (mode == Mode::none)
        return;

    const int bar = barAt (point.x);

    if (mode == Mode::ruler)
    {
        engine.setStartBar (bar);
        repaint();
        return;
    }

    const int track = trackAt (point.y);

    if (track < 0)
        return;

    // Mouse events can be far apart: on one track, fill the bars between them too.
    const int from = track == lastTrack ? lastBar : bar;

    for (int b = from;; b += bar > from ? 1 : -1)
    {
        apply (track, b);

        if (b == bar)
            break;
    }

    lastTrack = track;
    lastBar = bar;
}

void PlaylistGrid::mouseDown (const juce::MouseEvent& event)
{
    if (event.mods.isLeftButtonDown() || event.mods.isRightButtonDown())
        press (event.getPosition(), event.mods.isRightButtonDown());
}

void PlaylistGrid::mouseDrag (const juce::MouseEvent& event)     { drag (event.getPosition()); }

void PlaylistGrid::paint (juce::Graphics& g)
{
    const auto clip = g.getClipBounds();
    const int first = barAt (clip.getX()), last = barAt (clip.getRight());
    const int length = engine.songLength();
    const int playing = engine.getPlayingBar();

    for (int bar = first; bar <= last; ++bar)
    {
        for (int track = 0; track < Engine::numTracks; ++track)
        {
            const auto cell = cellBounds (track, bar);
            g.setColour (juce::Colour (bar % 8 < 4 ? 0xff2e3644 : 0xff29303c));
            g.fillRect (cell.withTrimmedBottom (1));
            g.setColour (juce::Colour (bar % 4 == 0 ? 0xff0f1218 : 0xff1f252f));
            g.fillRect (cell.withWidth (1));

            if (const auto pattern = engine.getClip (track, bar))
            {
                const auto body = cell.reduced (2, 3).toFloat();
                g.setColour (patternColour (*pattern));
                g.fillRoundedRectangle (body, 4.0f);
                g.setColour (colours::background);
                g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
                g.drawText ("P" + juce::String (*pattern + 1), body, juce::Justification::centred);
            }
        }

        const juce::Rectangle<int> number (bar * barWidth, 0, barWidth, rulerHeight - 2);

        if (bar == engine.getStartBar())
        {
            g.setColour (colours::accent);
            g.fillRoundedRectangle (number.reduced (3, 1).toFloat(), 4.0f);
        }

        g.setColour (bar == engine.getStartBar() ? colours::background : colours::muted);
        g.setFont (juce::FontOptions (12.0f, bar % 4 == 0 ? juce::Font::bold : juce::Font::plain));
        g.drawText (juce::String (bar + 1), number, juce::Justification::centred);
    }

    if (length > 0)                                    // where the song starts again
    {
        g.setColour (colours::muted.withAlpha (0.5f));
        g.fillRect (length * barWidth - 1, rulerHeight, 2, Engine::numTracks * rowNow());
    }

    if (playing >= 0)
    {
        const int step = juce::jmax (0, engine.getPlayingStep());
        g.setColour (juce::Colours::white);
        g.fillRect (playing * barWidth + barWidth * step / Engine::numSteps, 0, 2, rulerHeight + Engine::numTracks * rowNow());
    }
}

//==============================================================================
PlaylistView::PlaylistView (Engine& e) : engine (e), bars (e)
{
    title.setText ("Playlista", juce::dontSendNotification);
    title.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    hint.setColour (juce::Label::textColourId, colours::muted);
    hint.setJustificationType (juce::Justification::centredRight);

    bars.onEdit = [this]
    {
        if (onEdit != nullptr)
            onEdit();
    };

    bars.setSize (PlaylistGrid::preferredWidth, PlaylistGrid::preferredHeight);
    viewport.setViewedComponent (&bars, false);
    viewport.setScrollBarsShown (true, true);
    viewport.setScrollBarThickness (10);
    viewport.setWantsKeyboardFocus (false);
    viewport.getHorizontalScrollBar().setWantsKeyboardFocus (false);
    viewport.getVerticalScrollBar().setWantsKeyboardFocus (false);
    addAndMakeVisible (viewport);
    addAndMakeVisible (title);
    addAndMakeVisible (hint);

    refresh();
    startTimerHz (30);
}

void PlaylistView::refresh()
{
    hint.setText (utf8 ("Lewy przycisk wstawia Pattern ") + juce::String (engine.getPattern() + 1)
                      + utf8 (", prawy usuwa."),
                  juce::dontSendNotification);
    bars.repaint();
}

void PlaylistView::follow()
{
    const int bar = engine.getPlayingBar();

    if (bar < 0)
    {
        followedBar = -1;
        return;
    }

    if (bars.isHeld())          // moving under a held button would paint bars never pointed at
        return;

    const int before = std::exchange (followedBar, bar);
    const auto view = viewport.getViewArea();

    // Whoever scrolled away from the song is left there, until the song is back in view.
    const auto visible = [&] (int b)
    {
        return view.getHorizontalRange().intersects (bars.cellBounds (0, b).getHorizontalRange());
    };

    if (before >= 0 && ! visible (before) && ! visible (bar))
    {
        followedBar = before;
        return;
    }

    const auto cell = bars.cellBounds (0, bar);

    if (cell.getX() < view.getX() || cell.getRight() > view.getRight())
        viewport.setViewPosition (cell.getX(), viewport.getViewPositionY());
}

void PlaylistView::paint (juce::Graphics& g)
{
    g.setColour (colours::panel);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);

    // The track names stay put while the bars scroll; they follow them up and down.
    const auto names = viewport.getBounds().withX (12).withWidth (namesWidth);
    g.reduceClipRegion (names);
    g.setFont (juce::FontOptions (13.0f));
    g.setColour (colours::muted);

    for (int track = 0; track < Engine::numTracks; ++track)
    {
        const auto row = bars.cellBounds (track, 0);
        g.drawText (utf8 ("Ścieżka ") + juce::String (track + 1),
                    names.getX(), names.getY() + row.getY() - viewport.getViewPositionY(),
                    namesWidth, row.getHeight(), juce::Justification::centredLeft);
    }
}

void PlaylistView::resized()
{
    auto area = getLocalBounds().reduced (12, 0);
    auto header = area.removeFromTop (headerHeight).reduced (0, 5);
    title.setBounds (header.removeFromLeft (110));
    hint.setBounds (header);

    area.removeFromBottom (6);
    area.removeFromLeft (namesWidth);
    viewport.setBounds (area);
    bars.setSize (PlaylistGrid::preferredWidth,
                  juce::jmax (PlaylistGrid::preferredHeight, area.getHeight() - viewport.getScrollBarThickness()));
}

void PlaylistView::timerCallback()
{
    const int bar = engine.getPlayingBar();
    const int step = bar < 0 ? -1 : engine.getPlayingStep();

    if (engine.getPattern() != shownPattern)
    {
        shownPattern = engine.getPattern();
        refresh();
    }

    if (bar != shownBar)
        follow();

    if (bar != shownBar || step != shownStep || engine.getStartBar() != shownStart)
    {
        shownBar = bar;
        shownStep = step;
        shownStart = engine.getStartBar();
        bars.repaint();
    }

    if (viewport.getViewPositionY() != shownScroll)
    {
        shownScroll = viewport.getViewPositionY();
        repaint();
    }
}
