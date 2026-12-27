#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include "browser/BrowserModel.h"
#include "browser/LibraryScan.h"
#include "engine/BackgroundLoader.h"
#include "engine/DeviceKeeper.h"
#include "engine/Engine.h"
#include "BrowserView.h"
#include "PianoRollView.h"
#include "RackView.h"
#include "StatusLine.h"

/** The whole window content: transport and patterns, the sound browser, the channel
    rack, the piano roll under it and a message line. Owns the engine and the audio device. */
class MainView : public juce::Component,
                 public juce::DragAndDropContainer,
                 private juce::ChangeListener,
                 private juce::Timer
{
public:
    MainView();
    ~MainView() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    void showDemoBeat();                                   // a simple beat in P1, for pictures of the window
    void waitForBackgroundWork();                          // for those pictures: sounds and list in place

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
    void timerCallback() override;                                     // position display, background results
    void togglePlay();
    void choosePattern (int pattern);
    void chooseSample();
    void load (int index, const juce::File&, bool playWhenReady);   // index in the channel list
    void dropSound (int index, const juce::File&);         // index past the end: a new channel
    void addChannel();
    void removeChannel (int index);
    void channelsChanged();
    void openRoll();                                       // for the selected channel
    void closeRoll();
    void collectResults();                                 // from the loader and the folder scan
    void scanFolders();
    void chooseFolder();
    void showChannel();                                    // the header follows the selected channel
    void showMessage (const juce::String&);
    void refreshMessage();

    Engine engine;
    EngineSource source { engine };
    juce::AudioDeviceManager devices;
    DeviceKeeper keeper { devices };
    juce::AudioSourcePlayer player;
    StatusLine status;

    juce::TextButton playButton { "Play" };
    juce::Slider tempo;
    juce::Label position;
    std::array<juce::TextButton, Engine::numPatterns> patternButtons;
    juce::Label rackTitle, soundName, message;
    juce::TextButton loadButton;
    ChannelList channels { engine };
    RackView rack { engine, channels };
    juce::Viewport rackViewport;
    PianoRollView pianoRoll { engine };
    juce::Rectangle<int> rackArea;                         // the panel behind the rack
    BrowserModel browserModel;
    BrowserView browser { browserModel };
    BackgroundLoader loader;
    LibraryScan scan;
    std::array<bool, Engine::maxChannels> playWhenReady {};   // by engine slot
    bool packsOpened = false;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::File lastFolder;
    bool silentHint = false;                               // "nothing to hear" is on screen

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainView)
};
