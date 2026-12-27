#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "engine/DeviceKeeper.h"
#include "engine/Engine.h"
#include "StatusLine.h"

/** The whole window content: transport, one loaded sound and a message line.
    Owns the engine and the audio device. */
class MainView : public juce::Component,
                 private juce::ChangeListener
{
public:
    MainView();
    ~MainView() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    struct EngineSource : juce::AudioSource
    {
        explicit EngineSource (Engine& e) : engine (e) {}

        void prepareToPlay (int blockSize, double sampleRate) override { engine.prepare (sampleRate, blockSize); }
        void releaseResources() override {}

        void getNextAudioBlock (const juce::AudioSourceChannelInfo& info) override
        {
            // A view of the device buffer: nothing is copied or allocated.
            juce::AudioBuffer<float> block (info.buffer->getArrayOfWritePointers(),
                                            info.buffer->getNumChannels(),
                                            info.startSample, info.numSamples);
            engine.process (block);
        }

        Engine& engine;
    };

    void changeListenerCallback (juce::ChangeBroadcaster*) override;   // the audio device changed
    void togglePlay();
    void chooseSample();
    void load (const juce::File&);
    void showMessage (const juce::String&);

    Engine engine;
    EngineSource source { engine };
    juce::AudioDeviceManager devices;
    DeviceKeeper keeper { devices };
    juce::AudioSourcePlayer player;
    StatusLine status;

    juce::TextButton playButton { "Play" };
    juce::Slider tempo;
    juce::TextButton loadButton;
    juce::Label fileName, message;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::File lastFolder;
    bool hasSample = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainView)
};
