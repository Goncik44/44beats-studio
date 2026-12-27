#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include <optional>
#include <vector>
#include "ChannelPlayer.h"
#include "Clock.h"
#include "SampleLoader.h"

enum class NoteType { normal, slide, roll2, roll3, roll4 };

/** One note of the piano roll; where it starts and how high it is say where it lives. */
struct Note
{
    int length = 0;                                    // steps; 0 = the whole sound plays
    NoteType type = NoteType::normal;
};

/** The channel rack as sound: up to sixteen channels, eight patterns of sixteen steps.
    process() runs on the audio thread and never allocates, frees, waits or
    touches the disk; everything else is for the window thread. The patterns and
    channel settings live here, so the window always shows what is playing. */
class Engine
{
public:
    static constexpr int maxChannels = 16;
    static constexpr int defaultChannels = 5;
    static constexpr int minPitch = -12, maxPitch = 12;   // semitones from the sound's own pitch
    static constexpr int numPatterns = 8;
    static constexpr int numTracks = 5;                // of the playlist
    static constexpr int maxBars = 128;
    static constexpr int numSteps = 16;
    static constexpr float headroom = 0.5f;            // room for channels adding up, until the mixer

    void prepare (double sampleRate, int maxBlock);    // only while process() is not running
    void process (juce::AudioBuffer<float>& out) noexcept;

    void setSample (int channel, std::shared_ptr<const Sample> sample);
    bool hasSample (int channel) const;

    void setStep (int pattern, int channel, int step, bool on) noexcept;   // rack view of the notes
    bool getStep (int pattern, int channel, int step) const noexcept;
    void setNote (int pattern, int channel, int step, int pitch, Note) noexcept;
    void removeNote (int pattern, int channel, int step, int pitch) noexcept;
    std::optional<Note> getNote (int pattern, int channel, int step, int pitch) const noexcept;
    void clearChannel (int channel);                   // notes, sound and settings
    void setPattern (int newPattern) noexcept;
    int getPattern() const noexcept                    { return pattern; }
    void copyPattern (int from, int to) noexcept;      // replaces what `to` had
    void clearPattern (int pattern) noexcept;

    void setClip (int track, int bar, int pattern) noexcept;
    void removeClip (int track, int bar) noexcept;
    std::optional<int> getClip (int track, int bar) const noexcept;
    int songLength() const noexcept;                   // bars up to the last clip
    void setSongMode (bool song) noexcept              { songMode = song; }
    bool isSongMode() const noexcept                   { return songMode; }
    void setStartBar (int bar) noexcept                { startBar = juce::jlimit (0, maxBars - 1, bar); }
    int getStartBar() const noexcept                   { return startBar; }
    int getPlayingBar() const noexcept                 { return playingBar; }  // -1 unless a song plays

    bool somethingToHear() const;                      // Play would be heard: notes on a channel with a sound

    void setVolume (int channel, float volume) noexcept;       // 0..1
    float getVolume (int channel) const noexcept;
    void setMuted (int channel, bool muted) noexcept;
    bool isMuted (int channel) const noexcept;
    void setCutsItself (int channel, bool cuts) noexcept;
    bool getCutsItself (int channel) const noexcept    { return isChannel (channel) && channels[(size_t) channel].cutsItself; }

    void audition (int channel, int pitch = 0) noexcept;   // one preview at a time, even when stopped

    void preview (std::shared_ptr<const Sample> sample);   // plays a sound that is on no channel
    void stopPreview()                                 // also ends a sound tried on a channel
    {
        preview (nullptr);
        silencePreviews = true;
    }

    void setPlaying (bool shouldPlay) noexcept         { playing = shouldPlay; }
    bool isPlaying() const noexcept                    { return playing; }
    void setBpm (double newBpm) noexcept               { bpm = newBpm; }
    double getBpm() const noexcept                     { return bpm; }
    int getPlayingStep() const noexcept                { return playingStep; }   // -1 when stopped

private:
    struct Channel
    {
        std::shared_ptr<const Sample> source;          // window thread: as loaded from disk
        std::shared_ptr<const Sample> pending;         // handover to the audio thread
        bool hasPending = false;

        std::atomic<float> volume { 0.8f };
        std::atomic<bool> muted { false };
        std::atomic<bool> cutsItself { false };

        ChannelPlayer player;                          // audio thread
        float gain = 0.0f;                             // audio thread: level used last block
    };

    static bool isChannel (int channel) noexcept       { return channel >= 0 && channel < maxChannels; }
    static bool isStep (int pattern, int channel, int step) noexcept
    {
        return pattern >= 0 && pattern < numPatterns && isChannel (channel) && step >= 0 && step < numSteps;
    }

    static constexpr int numPitches = maxPitch - minPitch + 1;

    /** One note packed into a number, 0 for none, so the audio thread can read it at any time. */
    using Cell = std::atomic<unsigned>;

    static size_t cellIndex (int pattern, int channel, int step, int pitch) noexcept
    {
        return (size_t) (((pattern * maxChannels + channel) * numSteps + step) * numPitches + pitch - minPitch);
    }

    static std::optional<Note> unpack (unsigned cell) noexcept
    {
        if (cell == 0)
            return {};

        return Note { (int) (cell & 0xff), (NoteType) ((cell >> 8) & 0x7) };
    }

    bool hasNotes (int pattern, int channel) const noexcept;
    void playTick (int tick) noexcept;                 // audio thread
    int patternsNow (int tick, int* playingNow) noexcept;   // audio thread: which patterns sound
    int slideTicksAt (int pattern, int channel, int step) const noexcept;   // -1: a new note starts
    void renderChannels (juce::AudioBuffer<float>& out, int from, int to,
                         const float* gainAtStart, const float* gainAtEnd) noexcept;

    static float targetGain (const Channel& channel) noexcept
    {
        return channel.muted ? 0.0f : channel.volume.load() * headroom;
    }

    void publish (Channel&);                           // hands the source, at device rate, to the audio thread
    void takeNewSamples (juce::AudioBuffer<float>& out) noexcept;
    static constexpr int previewSlot = maxChannels;

    juce::CriticalSection controlLock;                 // window thread
    double deviceRate = 0.0;

    juce::SpinLock swapLock;                           // the audio thread only tries it, and only swaps

    std::array<Channel, maxChannels + 1> channels;     // the last one plays browser previews
    std::vector<Cell> notes = std::vector<Cell> ((size_t) numPatterns * maxChannels * numSteps * numPitches);
    std::atomic<int> pattern { 0 };
    std::atomic<unsigned> auditions { 0 };             // one bit per channel
    std::array<std::atomic<int>, maxChannels> auditionPitch {};
    std::atomic<bool> silencePreviews { false };

    Clock clock;                                       // audio thread
    bool wasPlaying = false;

    std::atomic<bool> playing { false };
    std::atomic<double> bpm { 140.0 };
    std::atomic<int> playingStep { -1 };

    std::array<std::array<std::atomic<int>, maxBars>, numTracks> clips {};   // pattern + 1, 0 for none
    std::atomic<bool> songMode { false };
    std::atomic<int> startBar { 0 };
    std::atomic<int> playingBar { -1 };
    int songBar = 0;                                   // audio thread
    bool barStarted = false;                           // audio thread: a first tick has been played
};
