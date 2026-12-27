#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include "ChannelPlayer.h"
#include "Clock.h"
#include "SampleLoader.h"

/** The channel rack as sound: five channels, four patterns of sixteen steps.
    process() runs on the audio thread and never allocates, frees, waits or
    touches the disk; everything else is for the window thread. The patterns and
    channel settings live here, so the window always shows what is playing. */
class Engine
{
public:
    static constexpr int numChannels = 5;
    static constexpr int numPatterns = 4;
    static constexpr int numSteps = 16;
    static constexpr float headroom = 0.5f;            // room for channels adding up, until the mixer

    void prepare (double sampleRate, int maxBlock);    // only while process() is not running
    void process (juce::AudioBuffer<float>& out) noexcept;

    void setSample (int channel, std::shared_ptr<const Sample> sample);
    bool hasSample (int channel) const;

    void setStep (int pattern, int channel, int step, bool on) noexcept;
    bool getStep (int pattern, int channel, int step) const noexcept;
    void setPattern (int newPattern) noexcept;
    int getPattern() const noexcept                    { return pattern; }
    bool patternIsAudible() const;                     // a step on a channel that has a sound

    void setVolume (int channel, float volume) noexcept;       // 0..1
    float getVolume (int channel) const noexcept;
    void setMuted (int channel, bool muted) noexcept;
    bool isMuted (int channel) const noexcept;
    void setCutsItself (int channel, bool cuts) noexcept;

    void audition (int channel) noexcept;              // one preview at a time, even when stopped

    void preview (std::shared_ptr<const Sample> sample);   // plays a sound that is on no channel
    void stopPreview()                                 // also ends a sound tried on a channel
    {
        preview (nullptr);
        silencePreviews = true;
    }

    void setPlaying (bool shouldPlay) noexcept         { playing = shouldPlay; }
    bool isPlaying() const noexcept                    { return playing; }
    void setBpm (double newBpm) noexcept               { bpm = newBpm; }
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

    static bool isChannel (int channel) noexcept       { return channel >= 0 && channel < numChannels; }
    static bool isStep (int pattern, int channel, int step) noexcept
    {
        return pattern >= 0 && pattern < numPatterns && isChannel (channel) && step >= 0 && step < numSteps;
    }

    static float targetGain (const Channel& channel) noexcept
    {
        return channel.muted ? 0.0f : channel.volume.load() * headroom;
    }

    void publish (Channel&);                           // hands the source, at device rate, to the audio thread
    void takeNewSamples (juce::AudioBuffer<float>& out) noexcept;
    static constexpr int previewSlot = numChannels;

    juce::CriticalSection controlLock;                 // window thread
    double deviceRate = 0.0;

    juce::SpinLock swapLock;                           // the audio thread only tries it, and only swaps

    std::array<Channel, numChannels + 1> channels;     // the last one plays browser previews
    std::array<std::array<std::atomic<unsigned>, numChannels>, numPatterns> steps {};   // one bit per step
    std::atomic<int> pattern { 0 };
    std::atomic<unsigned> auditions { 0 };             // one bit per channel
    std::atomic<bool> silencePreviews { false };

    Clock clock;                                       // audio thread
    bool wasPlaying = false;

    std::atomic<bool> playing { false };
    std::atomic<double> bpm { 140.0 };
    std::atomic<int> playingStep { -1 };
};
