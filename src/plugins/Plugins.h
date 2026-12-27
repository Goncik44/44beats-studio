#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <memory>
#include "engine/Instrument.h"

/** A loaded VST3 instrument, as the engine plays it. Everything but process()
    is for the window thread; so is destroying it. */
class PluginInstrument : public Instrument,
                         private juce::AudioPlayHead
{
public:
    PluginInstrument (std::unique_ptr<juce::AudioPluginInstance>, const juce::PluginDescription&);
    ~PluginInstrument() override;

    void prepare (double sampleRate, int maxBlock) override;
    void process (juce::AudioBuffer<float>& stereo, juce::MidiBuffer&, const Transport&) noexcept override;
    juce::MemoryBlock getState() override;
    void setState (const juce::MemoryBlock&);
    void setOffline() override;
    juce::Component* createEditor() override;

    juce::String name() const                      { return details.name; }
    juce::String description() const;                // what restore() needs to load it again
    juce::AudioPluginInstance& instance()          { return *plugin; }

private:
    juce::Optional<PositionInfo> getPosition() const override;

    std::unique_ptr<juce::AudioPluginInstance> plugin;
    juce::PluginDescription details;
    juce::AudioBuffer<float> buffer;                 // as wide as the plugin wants
    Transport now;
    double rate = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginInstrument)
};

/** Finds VST3 files and loads instruments from them. Window thread only. */
class PluginHost
{
public:
    PluginHost();

    /** The plugins in these folders, by name. Nothing is loaded. */
    static juce::Array<juce::File> find (const juce::Array<juce::File>& folders);
    static juce::Array<juce::File> systemFolders();

    std::shared_ptr<PluginInstrument> load (const juce::File&, juce::String& error);
    std::shared_ptr<PluginInstrument> restore (const juce::String& description, const juce::MemoryBlock& state,
                                               juce::String& error);

private:
    std::shared_ptr<PluginInstrument> create (const juce::PluginDescription&, juce::String& error);

    juce::AudioPluginFormatManager manager;

    JUCE_DECLARE_NON_COPYABLE (PluginHost)
};
