#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include "Clock.h"
#include "SampleLoader.h"

/** Plays one sample on every beat. process() runs on the audio thread and never
    allocates, frees, waits or touches the disk; everything else is for the window thread. */
class Engine
{
public:
    void prepare (double sampleRate, int maxBlock);    // only while process() is not running
    void setSample (std::shared_ptr<const Sample> sample);
    void setPlaying (bool shouldPlay) noexcept   { playing = shouldPlay; }
    bool isPlaying() const noexcept              { return playing; }
    void setBpm (double newBpm) noexcept         { bpm = newBpm; }

    void process (juce::AudioBuffer<float>& out) noexcept;

private:
    struct Voice
    {
        int position = 0;      // next sample to play
        int delay = 0;         // samples into the current block before it starts
        bool active = false;
        int fadeAt = 0;        // samples into the current block where its fade starts
        int fadeLeft = -1;     // samples of fade still to play, -1 while at full level
    };

    void publish();                                    // hands the source, at device rate, to the audio thread
    void startVoice (int offset) noexcept;
    void render (juce::AudioBuffer<float>& out, bool fadeOut) noexcept;

    // window thread
    juce::CriticalSection controlLock;
    std::shared_ptr<const Sample> source;              // as loaded from disk
    double deviceRate = 0.0;

    // handover: the audio thread only swaps, so old buffers are freed on the window thread
    juce::SpinLock swapLock;
    std::shared_ptr<const Sample> pending;
    bool hasPending = false;

    // audio thread
    std::shared_ptr<const Sample> current;
    static constexpr int maxSounding = 8;
    std::array<Voice, 2 * maxSounding> voices {};      // the second half holds voices fading out
    int fadeLength = 1;
    Clock clock;
    bool wasPlaying = false;

    std::atomic<bool> playing { false };
    std::atomic<double> bpm { 140.0 };
};
