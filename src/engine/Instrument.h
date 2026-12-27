#pragma once
#include <juce_audio_basics/juce_audio_basics.h>

namespace juce { class Component; }

/** Where the song is, for instruments that follow the tempo. */
struct Transport
{
    double bpm = 140.0;
    bool playing = false;
    double quarters = 0.0;          // quarter notes since Play
};

/** A sound that is played with notes rather than loaded from a file: a plugin.
    The engine holds it by shared_ptr and never lets the audio thread destroy it. */
class Instrument
{
public:
    virtual ~Instrument() = default;

    virtual void prepare (double sampleRate, int maxBlock) = 0;     // never while process runs

    /** Audio thread. Replaces the buffer with what these notes make. */
    virtual void process (juce::AudioBuffer<float>& stereo, juce::MidiBuffer&, const Transport&) noexcept = 0;

    virtual juce::MemoryBlock getState() = 0;                       // window thread
    virtual void setOffline() {}                                    // rendering to a file
    virtual juce::Component* createEditor()      { return nullptr; }  // the caller owns it
};
