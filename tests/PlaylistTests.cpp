#include <juce_gui_basics/juce_gui_basics.h>
#include "ui/Channels.h"
#include "ui/PlaylistView.h"

struct PlaylistTests : juce::UnitTest
{
    PlaylistTests() : juce::UnitTest ("Playlist") {}

    static int clipsIn (const Engine& engine)
    {
        int count = 0;

        for (int track = 0; track < Engine::numTracks; ++track)
            for (int bar = 0; bar < Engine::maxBars; ++bar)
                count += engine.getClip (track, bar).has_value() ? 1 : 0;

        return count;
    }

    void runTest() override
    {
        Engine engine;
        PlaylistGrid grid (engine);
        grid.setSize (PlaylistGrid::preferredWidth, PlaylistGrid::preferredHeight);

        const auto at = [&grid] (int track, int bar) { return grid.cellBounds (track, bar).getCentre(); };
        const auto click = [&grid] (juce::Point<int> p, bool erase = false) { grid.press (p, erase); grid.release(); };
        const auto clear = [&engine]
        {
            for (int track = 0; track < Engine::numTracks; ++track)
                for (int bar = 0; bar < Engine::maxBars; ++bar)
                    engine.removeClip (track, bar);
        };

        beginTest ("a click puts the current pattern, the right button takes it away");
        {
            int edits = 0;
            grid.onEdit = [&edits] { ++edits; };
            engine.setPattern (2);
            click (at (1, 3));
            expect (engine.getClip (1, 3) == 2);
            expectEquals (clipsIn (engine), 1);

            engine.setPattern (5);
            click (at (1, 3));                                  // painting over it
            expect (engine.getClip (1, 3) == 5);
            click (at (1, 3), true);
            expectEquals (clipsIn (engine), 0);
            expectEquals (edits, 3);
            click (at (1, 3), true);                            // nothing there: nothing changed
            expectEquals (edits, 3);
            grid.onEdit = nullptr;
        }

        beginTest ("dragging paints every bar it passes, also when the mouse jumps");
        {
            clear();
            engine.setPattern (0);
            grid.press (at (2, 1), false);
            grid.drag (at (2, 6));
            grid.drag (at (2, 4));
            grid.release();
            expectEquals (clipsIn (engine), 6);

            grid.press (at (2, 6), true);
            grid.drag (at (2, 1));
            grid.release();
            expectEquals (clipsIn (engine), 0);

            grid.drag (at (2, 3));                               // after letting go nothing happens
            expectEquals (clipsIn (engine), 0);
        }

        beginTest ("the ruler chooses where Play starts and puts no clips");
        {
            clear();
            const auto ruler = [&grid] (int bar) { return juce::Point<int> (grid.cellBounds (0, bar).getCentreX(), 8); };
            click (ruler (4));
            expectEquals (engine.getStartBar(), 4);
            grid.press (ruler (1), false);
            grid.drag (at (3, 7));                              // dragged down off the ruler
            grid.release();
            expectEquals (engine.getStartBar(), 7);
            expectEquals (clipsIn (engine), 0);
        }

        beginTest ("clicks outside the tracks are ignored");
        {
            clear();
            click ({ -5, PlaylistGrid::rulerHeight + 5 });
            click ({ PlaylistGrid::preferredWidth + 5, PlaylistGrid::rulerHeight + 5 });
            click ({ 10, PlaylistGrid::preferredHeight + 5 });
            click ({ 10, -5 });
            expectEquals (clipsIn (engine), 0);
        }

        beginTest ("a clip is drawn in the colour of its pattern");
        {
            clear();
            engine.setClip (0, 0, 1);
            engine.setClip (4, 2, 6);
            const auto picture = grid.createComponentSnapshot ({ 0, 0, 300, PlaylistGrid::preferredHeight });
            const auto corner = [&] (int track, int bar)
            {
                const auto cell = grid.cellBounds (track, bar);
                return picture.getPixelAt (cell.getX() + 6, cell.getY() + 6);
            };

            expect (corner (0, 0) == patternColour (1));
            expect (corner (4, 2) == patternColour (6));
            expect (corner (1, 0) != patternColour (1));
        }

        beginTest ("the view follows the song when the playing bar leaves it");
        {
            clear();
            for (int bar = 0; bar < 40; ++bar)
                engine.setClip (0, bar, 0);

            engine.prepare (48000, 96000);
            engine.setBpm (120);
            engine.setSongMode (true);
            engine.setStartBar (30);
            engine.setPlaying (true);
            juce::AudioBuffer<float> block (2, 4800);
            engine.process (block);

            PlaylistView view (engine);
            view.setSize (900, 240);
            expectEquals (view.firstVisibleX(), 0);
            view.follow();
            const auto x = view.grid().cellBounds (0, 30).getX();
            expect (view.firstVisibleX() > 0 && view.firstVisibleX() <= x);
            engine.setPlaying (false);
            engine.process (block);
            engine.setSongMode (false);
            engine.setStartBar (0);
        }

        // 120 BPM at 48 kHz: twenty blocks of 4800 samples are a bar.
        juce::AudioBuffer<float> block (2, 4800);
        const auto playBars = [&] (int count)
        {
            for (int i = 0; i < count * 20; ++i)
                engine.process (block);
        };
        const auto playSong = [&] (int fromBar)
        {
            clear();

            for (int bar = 0; bar < 60; ++bar)
                engine.setClip (0, bar, 0);

            engine.prepare (48000, 4800);
            engine.setBpm (120);
            engine.setSongMode (true);
            engine.setStartBar (fromBar);
            engine.setPlaying (true);
            engine.process (block);
        };
        const auto stopSong = [&]
        {
            engine.setPlaying (false);
            engine.process (block);
            engine.setSongMode (false);
            engine.setStartBar (0);
        };

        beginTest ("a view scrolled away from the song is left where it is");
        {
            playSong (30);
            PlaylistView view (engine);
            view.setSize (900, 240);
            view.follow();
            expect (view.firstVisibleX() > 0);
            view.showStart();                                   // the user scrolls elsewhere
            playBars (1);
            view.follow();
            expectEquals (view.firstVisibleX(), 0);
            stopSong();
        }

        beginTest ("the view holds still while the mouse button is down on it");
        {
            playSong (0);
            PlaylistView view (engine);
            view.setSize (900, 240);
            view.follow();
            view.grid().press (view.grid().cellBounds (2, 3).getCentre(), false);
            playBars (30);
            view.follow();
            expectEquals (view.firstVisibleX(), 0);
            view.grid().release();
            playBars (1);
            view.follow();
            expect (view.firstVisibleX() > 0);                  // and follows again afterwards
            stopSong();
        }
    }
};

static PlaylistTests playlistTests;
