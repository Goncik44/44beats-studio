#include "PianoRollView.h"
#include "Theme.h"
#include "Text.h"

namespace
{
    constexpr int numPitches = Engine::maxPitch - Engine::minPitch + 1;
    constexpr int resizeZone = 8;
    constexpr int dragStart = 4;                 // smaller movements are a shaky click
    constexpr int headerHeight = 36;

    bool isBlackKey (int pitch)
    {
        const int note = ((pitch % 12) + 12) % 12;
        return note == 1 || note == 3 || note == 6 || note == 8 || note == 10;
    }

    juce::String keyName (int pitch)             // pitch 0 is C5, the sound as recorded
    {
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const int key = 60 + pitch;
        return juce::String (names[key % 12]) + juce::String (key / 12);
    }

    int spanOf (const Note& note)                { return juce::jmax (1, note.length); }
}

//==============================================================================
PianoGrid::PianoGrid (Engine& e) : engine (e) {}

void PianoGrid::show (int channelSlot, juce::Colour c)
{
    slot = channelSlot;
    colour = c;
    mode = Mode::none;
    repaint();
}

juce::Rectangle<int> PianoGrid::cellBounds (int step, int pitch) const
{
    const int width = juce::jmax (Engine::numSteps, getWidth() - keysWidth);
    const int left = keysWidth + width * step / Engine::numSteps;
    const int right = keysWidth + width * (step + 1) / Engine::numSteps;

    return { left, (Engine::maxPitch - pitch) * rowHeight, right - left, rowHeight };
}

int PianoGrid::stepAt (int x) const
{
    for (int step = Engine::numSteps - 1; step > 0; --step)
        if (x >= cellBounds (step, 0).getX())
            return step;

    return 0;
}

int PianoGrid::pitchAt (int y) const
{
    return juce::jlimit (Engine::minPitch, Engine::maxPitch,
                         Engine::maxPitch - (int) std::floor ((double) y / rowHeight));
}

bool PianoGrid::isInGrid (juce::Point<int> p) const
{
    return p.x >= keysWidth && p.x < getWidth() && p.y >= 0 && p.y < preferredHeight;
}

bool PianoGrid::findNote (juce::Point<int> point, Position& start, Note& found) const
{
    const int step = stepAt (point.x), pitch = pitchAt (point.y);

    for (int from = step; from >= 0; --from)          // the note that started last wins
        if (const auto note = engine.getNote (engine.getPattern(), slot, from, pitch);
            note.has_value() && from + spanOf (*note) > step)
        {
            start = { from, pitch };
            found = *note;
            return true;
        }

    return false;
}

bool PianoGrid::isResizeEdge (juce::Point<int> point, Position start, const Note& note) const
{
    return point.x >= cellBounds (start.step + spanOf (note) - 1, start.pitch).getRight() - resizeZone;
}

void PianoGrid::changed()
{
    repaint();

    if (onEdit != nullptr)
        onEdit();
}

void PianoGrid::audition (int pitch)
{
    if (! engine.isPlaying())
        engine.audition (slot, pitch);
}

void PianoGrid::eraseAt (juce::Point<int> point)
{
    Position start;
    Note note;

    if (isInGrid (point) && findNote (point, start, note))
    {
        engine.removeNote (engine.getPattern(), slot, start.step, start.pitch);
        changed();
    }
}

void PianoGrid::press (juce::Point<int> point, bool erase)
{
    mode = Mode::none;
    last = pressedAt = point;
    moved = false;
    heldPattern = engine.getPattern();

    if (point.x >= 0 && point.x < keysWidth)
    {
        if (point.y >= 0 && point.y < preferredHeight)
            engine.audition (slot, pitchAt (point.y));          // a key can be tried while playing too

        return;
    }

    if (! isInGrid (point))
        return;

    if (erase)
    {
        mode = Mode::erase;
        eraseAt (point);
        return;
    }

    Note note;

    Position found;

    if (findNote (point, found, note))
    {
        const bool edge = isResizeEdge (point, found, note);

        // The slide tool puts a slide further along a note's own row instead of grabbing it.
        const bool slideOnTop = tool == NoteType::slide && note.type != NoteType::slide
                                && ! edge && stepAt (point.x) > found.step;

        if (! slideOnTop)
        {
            held = found;
            mode = edge ? Mode::resize : Mode::move;
            grabbedAt = stepAt (point.x) - held.step;
            return;
        }
    }

    held = { stepAt (point.x), pitchAt (point.y) };
    engine.setNote (engine.getPattern(), slot, held.step, held.pitch, { 0, tool });
    mode = Mode::create;
    stretched = false;
    audition (held.pitch);
    changed();
}

void PianoGrid::drag (juce::Point<int> point)
{
    if (engine.getPattern() != heldPattern)          // never edit what is no longer shown
        mode = Mode::none;

    if (mode == Mode::none)
        return;

    if (mode == Mode::erase)
    {
        // Mouse events can be far apart; visit what lies between them too.
        const int pieces = juce::jmax (1, last.getDistanceFrom (point) / 6);

        for (int i = 1; i <= pieces; ++i)
            eraseAt (last + (point - last) * i / pieces);

        last = point;
        return;
    }

    moved = moved || point.getDistanceFrom (pressedAt) >= dragStart;

    if (! moved)
        return;

    const int pattern = engine.getPattern();
    const auto current = engine.getNote (pattern, slot, held.step, held.pitch);

    if (! current.has_value())                 // gone meanwhile, for example the pattern changed
    {
        mode = Mode::none;
        return;
    }

    auto note = *current;
    const int step = stepAt (point.x);

    if (mode == Mode::move)
    {
        const Position target { juce::jlimit (0, Engine::numSteps - spanOf (note), step - grabbedAt),
                                pitchAt (point.y) };

        if ((target.step == held.step && target.pitch == held.pitch)
            || engine.getNote (pattern, slot, target.step, target.pitch).has_value())
            return;

        engine.removeNote (pattern, slot, held.step, held.pitch);
        engine.setNote (pattern, slot, target.step, target.pitch, note);

        if (target.pitch != held.pitch)
            audition (target.pitch);

        held = target;
        changed();
        return;
    }

    // Making or resizing: the length follows the mouse.
    stretched = stretched || mode == Mode::resize || step > held.step;

    if (! stretched)
        return;

    const int length = juce::jmax (1, step - held.step + 1);

    if (length != note.length)
    {
        note.length = length;
        engine.setNote (pattern, slot, held.step, held.pitch, note);
        changed();
    }
}

void PianoGrid::mouseDown (const juce::MouseEvent& event)
{
    if (event.mods.isLeftButtonDown() || event.mods.isRightButtonDown())
        press (event.getPosition(), event.mods.isRightButtonDown());
}

void PianoGrid::mouseDrag (const juce::MouseEvent& event)     { drag (event.getPosition()); }

void PianoGrid::mouseMove (const juce::MouseEvent& event)
{
    Position start;
    Note note;
    const bool onEdge = isInGrid (event.getPosition()) && findNote (event.getPosition(), start, note)
                        && isResizeEdge (event.getPosition(), start, note);

    setMouseCursor (onEdge ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void PianoGrid::paint (juce::Graphics& g)
{
    const int pattern = engine.getPattern();
    const int playing = engine.getPlayingStep();
    const int gridRight = cellBounds (Engine::numSteps - 1, 0).getRight();

    for (int pitch = Engine::minPitch; pitch <= Engine::maxPitch; ++pitch)
    {
        const auto row = cellBounds (0, pitch);
        const bool black = isBlackKey (pitch);

        g.setColour (juce::Colour (black ? 0xff262d39 : 0xff2e3644));
        g.fillRect (keysWidth, row.getY(), gridRight - keysWidth, rowHeight - 1);

        g.setColour (black ? juce::Colour (0xff12151b) : juce::Colour (0xffd5dae0));
        g.fillRect (0, row.getY(), keysWidth - 3, rowHeight - 1);
        g.setColour (black ? colours::text : colours::background);
        g.setFont (juce::FontOptions (11.0f, pitch % 12 == 0 ? juce::Font::bold : juce::Font::plain));
        g.drawText (keyName (pitch), 6, row.getY(), keysWidth - 12, rowHeight - 1, juce::Justification::centredLeft);
    }

    if (playing >= 0)
    {
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.fillRect (cellBounds (playing, 0).getX(), 0, cellBounds (playing, 0).getWidth(), preferredHeight);
    }

    for (int step = 1; step < Engine::numSteps; ++step)
    {
        g.setColour (step % 4 == 0 ? juce::Colour (0xff0f1218) : juce::Colour (0xff1f252f));
        g.fillRect (cellBounds (step, 0).getX(), 0, 1, preferredHeight);
    }

    for (int step = 0; step < Engine::numSteps; ++step)
        for (int pitch = Engine::minPitch; pitch <= Engine::maxPitch; ++pitch)
        {
            const auto note = engine.getNote (pattern, slot, step, pitch);

            if (! note.has_value())
                continue;

            const auto first = cellBounds (step, pitch);
            const auto endCell = cellBounds (juce::jmin (Engine::numSteps, step + spanOf (*note)) - 1, pitch);
            const auto body = first.getUnion (endCell).toFloat().reduced (1.5f, 1.0f);

            // A note with no length plays on: a tail fades out to the right.
            if (note->length == 0 && note->type == NoteType::normal)
            {
                g.setGradientFill ({ colour.withAlpha (0.45f), body.getRight(), 0.0f,
                                     colour.withAlpha (0.0f), body.getRight() + (float) first.getWidth(), 0.0f, false });
                g.fillRect (juce::Rectangle<float> (body.getRight(), body.getY() + 6.0f,
                                                    juce::jmin ((float) first.getWidth(), (float) gridRight - body.getRight()),
                                                    body.getHeight() - 12.0f));
            }

            g.setColour (colour);
            g.fillRoundedRectangle (body, 4.0f);
            g.setColour (colour.darker (0.8f));
            g.drawRoundedRectangle (body, 4.0f, 1.0f);

            if (note->length > 0 && note->type != NoteType::slide)
                g.fillRect (body.getRight() - 4.0f, body.getY() + 2.0f, 2.0f, body.getHeight() - 4.0f);

            if (note->type == NoteType::slide)
            {
                juce::Path arrow;
                arrow.addTriangle (body.getX() + 4.0f, body.getBottom() - 3.0f,
                                   body.getX() + 14.0f, body.getBottom() - 3.0f,
                                   body.getX() + 14.0f, body.getY() + 3.0f);
                g.fillPath (arrow);
            }
            else if (note->type >= NoteType::roll2)
            {
                const int parts = (int) note->type - (int) NoteType::roll2 + 2;

                for (int i = 1; i < spanOf (*note) * parts; ++i)
                    g.fillRect (body.getX() + (float) first.getWidth() * (float) i / (float) parts - 1.0f,
                                body.getY() + 2.0f, 2.0f, body.getHeight() - 4.0f);
            }
        }
}

//==============================================================================
PianoRollView::PianoRollView (Engine& e) : engine (e), notes (e)
{
    static const char* names[] = { "Nuta", "Slide", "Rolka 2×", "Rolka 3×", "Rolka 4×" };

    for (size_t i = 0; i < tools.size(); ++i)
    {
        auto& button = tools[i];
        const auto type = (NoteType) i;
        static const char* does[] = { "Zwykła nuta", "Slide: grający dźwięk prześlizguje się do tej wysokości",
                                      "Dwa uderzenia w kroku", "Trzy uderzenia w kroku", "Cztery uderzenia w kroku" };
        button.setButtonText (utf8 (names[i]));
        button.setTooltip (utf8 (does[i]));
        button.setClickingTogglesState (false);
        button.setColour (juce::TextButton::buttonOnColourId, colours::accent);
        button.setColour (juce::TextButton::textColourOnId, colours::background);
        button.onClick = [this, type]
        {
            notes.setTool (type);

            for (size_t other = 0; other < tools.size(); ++other)
                tools[other].setToggleState (other == (size_t) type, juce::dontSendNotification);

            if (onToolChosen != nullptr)
                onToolChosen (type);
        };
    }

    tools[0].setToggleState (true, juce::dontSendNotification);

    close.setButtonText ("Zamknij");
    close.setTooltip (utf8 ("Wróć do playlisty (F5)"));
    close.onClick = [this]
    {
        if (onClose != nullptr)
            onClose();
    };

    title.setFont (juce::FontOptions (15.0f, juce::Font::bold));

    notes.onEdit = [this]
    {
        if (onEdit != nullptr)
            onEdit();
    };

    // Nothing here keeps the keyboard, so Space means Play/Stop.
    viewport.setViewedComponent (&notes, false);
    viewport.setScrollBarsShown (true, false);
    viewport.setWantsKeyboardFocus (false);
    viewport.getVerticalScrollBar().setWantsKeyboardFocus (false);
    addAndMakeVisible (viewport);
    addAndMakeVisible (title);

    for (auto& button : tools)
    {
        button.setWantsKeyboardFocus (false);
        addAndMakeVisible (button);
    }

    close.setWantsKeyboardFocus (false);
    addAndMakeVisible (close);

    startTimerHz (30);
}

void PianoRollView::show (int channelSlot, const juce::String& name, juce::Colour colour)
{
    centre = centre || channelSlot != slot;
    slot = channelSlot;
    title.setText ("Piano roll: " + name, juce::dontSendNotification);
    notes.show (channelSlot, colour);
    resized();
}

void PianoRollView::paint (juce::Graphics& g)
{
    g.setColour (colours::panel);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
}

void PianoRollView::resized()
{
    auto area = getLocalBounds().reduced (12, 0);
    auto header = area.removeFromTop (headerHeight).reduced (0, 5);

    close.setBounds (header.removeFromRight (76));
    title.setBounds (header.removeFromLeft (header.getWidth() > 700 ? 190 : 130));

    const int toolWidth = juce::jlimit (1, 88, (header.getWidth() - 5 * 4) / 5);

    for (auto& button : tools)
    {
        button.setBounds (header.removeFromLeft (toolWidth));
        header.removeFromLeft (4);
    }

    area.removeFromBottom (8);

    // The key in the middle of the view stays there when the window changes size.
    const int middle = centre ? notes.cellBounds (0, 0).getCentreY()
                              : viewport.getViewPositionY() + viewport.getViewHeight() / 2;

    viewport.setBounds (area);
    notes.setSize (juce::jmax (1, area.getWidth() - viewport.getScrollBarThickness()), PianoGrid::preferredHeight);

    if (area.getHeight() > 0 && area.getWidth() > 0)
    {
        viewport.setViewPosition (0, middle - area.getHeight() / 2);
        centre = false;
    }
}

void PianoRollView::timerCallback()
{
    const int step = engine.getPlayingStep();
    const int pattern = engine.getPattern();

    if (step != shownStep || pattern != shownPattern)
    {
        shownStep = step;
        shownPattern = pattern;
        notes.repaint();
    }
}
