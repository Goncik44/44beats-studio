#include <juce_gui_basics/juce_gui_basics.h>
#include "ui/PianoRollView.h"

struct PianoRollTests : juce::UnitTest
{
    PianoRollTests() : juce::UnitTest ("Piano roll") {}

    static int notesIn (const Engine& engine, int slot)
    {
        int count = 0;

        for (int step = 0; step < Engine::numSteps; ++step)
            for (int pitch = Engine::minPitch; pitch <= Engine::maxPitch; ++pitch)
                count += engine.getNote (0, slot, step, pitch).has_value() ? 1 : 0;

        return count;
    }

    void runTest() override
    {
        constexpr int slot = 3;
        Engine engine;
        PianoGrid grid (engine);
        grid.setSize (PianoGrid::keysWidth + 16 * 40, PianoGrid::preferredHeight);
        grid.show (slot, juce::Colours::skyblue);

        const auto at = [&grid] (int step, int pitch) { return grid.cellBounds (step, pitch).getCentre(); };
        const auto click = [&grid] (juce::Point<int> p, bool erase = false) { grid.press (p, erase); grid.release(); };
        const auto clear = [&engine] { engine.clearChannel (slot); };
        const auto length = [&engine] (int step, int pitch)
        {
            const auto note = engine.getNote (0, slot, step, pitch);
            return note.has_value() ? note->length : -1;
        };

        beginTest ("a click puts a note of the chosen kind, its pitch from the row");
        {
            int edits = 0;
            grid.onEdit = [&edits] { ++edits; };
            click (at (2, 5));
            expectEquals (length (2, 5), 0);
            expectEquals (notesIn (engine, slot), 1);
            expectEquals (edits, 1);

            grid.setTool (NoteType::slide);
            click (at (6, -12));
            expect (engine.getNote (0, slot, 6, -12)->type == NoteType::slide);
            grid.setTool (NoteType::roll3);
            click (at (8, 12));
            expect (engine.getNote (0, slot, 8, 12)->type == NoteType::roll3);
            grid.setTool (NoteType::normal);
            grid.onEdit = nullptr;
        }

        beginTest ("dragging a new note sets its length");
        {
            clear();
            grid.press (at (4, 0), false);
            grid.drag (at (4, 0));
            expectEquals (length (4, 0), 0);                  // still just a click
            grid.drag (at (7, 0));
            expectEquals (length (4, 0), 4);
            grid.drag (at (4, 0));
            expectEquals (length (4, 0), 1);
            grid.drag (at (1, 0));
            expectEquals (length (4, 0), 1);
            grid.release();
            grid.drag (at (9, 0));                            // nothing held any more
            expectEquals (length (4, 0), 1);
        }

        beginTest ("the right button erases, also while dragging");
        {
            clear();
            click (at (0, 0));
            click (at (3, 0));
            grid.press (at (6, 0), false);
            grid.drag (at (9, 0));
            grid.release();

            grid.press (at (0, 0), true);
            grid.drag (at (8, 0));                            // over the second note and into the long one
            grid.release();
            expectEquals (notesIn (engine, slot), 0);
        }

        beginTest ("a note is dragged to another step and pitch");
        {
            clear();
            engine.setNote (0, slot, 2, 0, { 3 });
            grid.press (at (3, 0), false);                    // grabbed in its middle
            grid.drag (at (6, 4));
            grid.release();
            expectEquals (length (5, 4), 3);
            expectEquals (notesIn (engine, slot), 1);
        }

        beginTest ("notes stay inside the grid and never swallow each other");
        {
            clear();
            engine.setNote (0, slot, 2, 0, { 3 });
            grid.press (at (2, 0), false);
            grid.drag ({ 5000, -300 });
            expectEquals (length (13, 12), 3);
            grid.drag ({ -300, 5000 });
            expectEquals (length (0, -12), 3);
            grid.release();

            clear();
            engine.setNote (0, slot, 0, 0, {});
            engine.setNote (0, slot, 4, 0, { 2 });
            grid.press (at (0, 0), false);
            grid.drag (at (4, 0));
            grid.release();
            expectEquals (notesIn (engine, slot), 2);
            expectEquals (length (4, 0), 2);

            click ({ 5000, 5000 });
            click ({ PianoGrid::keysWidth + 100, -10 });
            expectEquals (notesIn (engine, slot), 2);
        }

        beginTest ("the right edge of a note resizes it");
        {
            clear();
            engine.setNote (0, slot, 0, 0, {});
            const auto cell = grid.cellBounds (0, 0);
            grid.press ({ cell.getRight() - 3, cell.getCentreY() }, false);
            grid.drag (at (5, 0));
            grid.release();
            expectEquals (length (0, 0), 6);
            expectEquals (notesIn (engine, slot), 1);
        }

        beginTest ("the slide tool adds a slide on the body of a long note");
        {
            clear();
            engine.setNote (0, slot, 0, 0, { 8 });
            grid.setTool (NoteType::slide);
            click (at (6, 0));
            expectEquals (notesIn (engine, slot), 2);
            expect (engine.getNote (0, slot, 6, 0).has_value()
                    && engine.getNote (0, slot, 6, 0)->type == NoteType::slide);
            expectEquals (length (0, 0), 8);

            grid.press (at (0, 0), false);                    // its first step still grabs the note
            grid.drag (at (0, 3));
            grid.release();
            expectEquals (length (0, 3), 8);

            const auto end = grid.cellBounds (7, 3);
            grid.press ({ end.getRight() - 3, end.getCentreY() }, false);      // its edge still resizes
            grid.drag (at (9, 3));
            grid.release();
            expectEquals (length (0, 3), 10);
            grid.setTool (NoteType::normal);
        }

        beginTest ("a shaky click changes nothing");
        {
            clear();
            engine.setNote (0, slot, 0, 0, {});
            const auto cell = grid.cellBounds (0, 0);
            grid.press ({ cell.getRight() - 2, cell.getCentreY() }, false);
            grid.drag ({ cell.getRight() + 1, cell.getCentreY() });
            grid.release();
            expectEquals (length (0, 0), 0);

            const auto other = grid.cellBounds (4, 0);
            grid.press ({ other.getRight() - 1, other.getCentreY() }, false);
            grid.drag ({ other.getRight() + 1, other.getCentreY() });
            grid.release();
            expectEquals (length (4, 0), 0);

            grid.press (at (0, 0), false);
            grid.drag (at (0, 0).translated (1, 2));
            grid.release();
            expectEquals (length (0, 0), 0);
            expectEquals (notesIn (engine, slot), 2);
        }

        beginTest ("changing the pattern during a drag leaves the other pattern alone");
        {
            clear();
            engine.setNote (1, slot, 2, 0, { 2 });
            grid.press (at (2, 0), false);                     // a new note in the first pattern
            engine.setPattern (1);
            grid.drag (at (9, 0));
            grid.release();
            expectEquals (engine.getNote (1, slot, 2, 0)->length, 2);
            expectEquals (length (2, 0), 0);
            engine.setPattern (0);
        }

        beginTest ("a key plays its pitch without writing a note");
        {
            clear();
            engine.prepare (48000, 4096);
            auto sample = std::make_shared<Sample>();
            sample->sampleRate = 48000;
            sample->audio.setSize (1, 48000);

            for (int i = 0; i < 48000; ++i)
                sample->audio.setSample (0, i, (float) i / 48000.0f);

            engine.setSample (slot, sample);
            engine.setVolume (slot, 1.0f);
            click ({ 10, grid.cellBounds (0, 12).getCentreY() });

            juce::AudioBuffer<float> out (2, 4096);
            engine.process (out);
            expectWithinAbsoluteError (out.getSample (0, 1000), 2000.0f / 48000.0f * Engine::headroom, 0.0001f);
            expectEquals (notesIn (engine, slot), 0);
        }

        beginTest ("notes are drawn in the colour of the channel");
        {
            clear();
            engine.setNote (0, slot, 1, 3, { 2 });
            const auto picture = grid.createComponentSnapshot (grid.getLocalBounds(), true, 1.0f);
            const auto inside = grid.cellBounds (1, 3).getCentre(), outside = grid.cellBounds (9, 3).getCentre();
            expect (picture.getPixelAt (inside.x, inside.y) == juce::Colours::skyblue);
            expect (picture.getPixelAt (outside.x, outside.y) != juce::Colours::skyblue);
        }

        beginTest ("in a narrow window the tools stay readable and C5 stays in sight");
        {
            PianoRollView view (engine);
            view.setSize (900, 460);
            view.show (slot, "808", juce::Colours::skyblue);
            view.setSize (696, 240);                            // the smallest window

            juce::Array<int> widths;

            for (auto* child : view.getChildren())
                if (auto* button = dynamic_cast<juce::TextButton*> (child))
                    if (button->getButtonText() != "Zamknij")
                        widths.add (button->getWidth());

            expectEquals (widths.size(), 5);

            for (const int width : widths)
                expect (width == widths[0] && width >= 72);

            const int middle = view.grid().getY() + view.grid().cellBounds (0, 0).getCentreY();
            const int shown = view.grid().getParentComponent()->getHeight();
            expect (std::abs (middle - shown / 2) <= PianoGrid::rowHeight);
        }

        beginTest ("the panel picks tools and can be closed");
        {
            PianoRollView view (engine);
            view.setSize (800, 300);
            view.show (slot, "808", juce::Colours::skyblue);
            expectEquals (view.channelSlot(), slot);

            int closed = 0;
            view.onClose = [&closed] { ++closed; };
            int titles = 0;

            for (auto* child : view.getChildren())
            {
                if (auto* label = dynamic_cast<juce::Label*> (child))
                    titles += label->getText().contains ("808") ? 1 : 0;

                if (auto* button = dynamic_cast<juce::TextButton*> (child))
                {
                    expect (! button->getWantsKeyboardFocus());

                    if (button->getButtonText() == "Slide")
                        button->onClick();

                    if (button->getButtonText() == "Zamknij")
                        button->onClick();
                }
            }

            expect (view.grid().getTool() == NoteType::slide);
            expectEquals (closed, 1);
            expectEquals (titles, 1);
        }
    }
};

static PianoRollTests pianoRollTests;
