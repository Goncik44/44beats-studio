#pragma once
#include <array>
#include <deque>
#include <vector>
#include "ChannelList.h"

/** Undo and redo of the music: notes, playlist, channels with their sounds, mixer and tempo.
    It keeps whole states, with the loaded sounds and plugins, so going back is instant.
    Settings inside a plugin are the plugin's own and are not undone. */
class History
{
public:
    static constexpr int longest = 100;

    History (Engine&, ChannelList&);

    void reset();                  // another project: nothing to go back to
    void commit();                 // call after a change has been made; nothing changed: nothing happens
    bool canUndo() const                     { return ! past.empty(); }
    bool canRedo() const                     { return ! future.empty(); }
    bool undo();
    bool redo();

    /** After undo or redo: channels whose sound had not been loaded yet (indexes in the list). */
    std::vector<int> waitingForSound() const;

private:
    struct Mix
    {
        float volume = 0.0f, filter = 1.0f;
        bool muted = false, cuts = false;
        std::array<bool, 4> effects {};
        bool operator== (const Mix&) const = default;
    };

    struct State
    {
        std::vector<ChannelStrip> strips;
        std::vector<Mix> mix;                                          // as strips
        std::vector<std::shared_ptr<const Sample>> samples;            // as strips; not compared
        std::vector<std::shared_ptr<Instrument>> instruments;          // as strips
        std::vector<std::array<int, 6>> notes;                         // pattern, slot, step, pitch, length, type
        std::vector<std::array<int, 3>> clips;                         // track, bar, pattern
        double tempo = 140.0;
        float master = 1.0f;
        bool limiter = true;

        bool sameAs (const State&) const;
    };

    State take() const;
    void put (const State&);

    Engine& engine;
    ChannelList& channels;
    State present;
    std::deque<State> past, future;
};
