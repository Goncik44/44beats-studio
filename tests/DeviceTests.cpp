#include <juce_audio_devices/juce_audio_devices.h>
#include "engine/DeviceKeeper.h"
#include "ui/StatusLine.h"
#include "Text.h"

namespace
{
    // A stand-in sound card: nothing is opened on this computer and nothing is heard.
    struct FakeDevice : juce::AudioIODevice
    {
        FakeDevice (const juce::String& name, bool refuses) : juce::AudioIODevice (name, "Fake"), broken (refuses) {}

        juce::StringArray getOutputChannelNames() override       { return { "L", "R" }; }
        juce::StringArray getInputChannelNames() override        { return {}; }
        juce::Array<double> getAvailableSampleRates() override   { return { 48000.0 }; }
        juce::Array<int> getAvailableBufferSizes() override      { return { 512 }; }
        int getDefaultBufferSize() override                      { return 512; }
        juce::String open (const juce::BigInteger&, const juce::BigInteger&, double, int) override
        {
            opened = ! broken;
            return broken ? "busy" : "";
        }
        void close() override                                    { opened = false; }
        bool isOpen() override                                   { return opened; }
        void start (juce::AudioIODeviceCallback*) override       {}
        void stop() override                                     {}
        bool isPlaying() override                                { return opened; }
        juce::String getLastError() override                     { return {}; }
        int getCurrentBufferSizeSamples() override               { return 512; }
        double getCurrentSampleRate() override                   { return 48000.0; }
        int getCurrentBitDepth() override                        { return 16; }
        juce::BigInteger getActiveOutputChannels() const override { return 3; }
        juce::BigInteger getActiveInputChannels() const override  { return {}; }
        int getOutputLatencyInSamples() override                 { return 0; }
        int getInputLatencyInSamples() override                  { return 0; }

        const bool broken;
        bool opened = false;
    };

    struct FakeType : juce::AudioIODeviceType
    {
        FakeType() : juce::AudioIODeviceType ("Fake") {}

        void scanForDevices() override {}
        juce::StringArray getDeviceNames (bool inputs) const override { return inputs ? juce::StringArray() : outputs; }
        int getDefaultDeviceIndex (bool) const override               { return 0; }
        int getIndexOfDevice (juce::AudioIODevice* d, bool inputs) const override
        {
            return d == nullptr || inputs ? -1 : outputs.indexOf (d->getName());
        }
        bool hasSeparateInputsAndOutputs() const override             { return true; }

        juce::AudioIODevice* createDevice (const juce::String& output, const juce::String&) override
        {
            if (! outputs.contains (output))
                return nullptr;

            ++created;
            return new FakeDevice (output, refuses);
        }

        void plug (juce::StringArray now)
        {
            outputs = std::move (now);
            callDeviceChangeListeners();
        }

        juce::StringArray outputs;
        bool refuses = false;
        int created = 0;
    };

    struct Rig
    {
        explicit Rig (juce::StringArray outputs)
        {
            auto owned = std::make_unique<FakeType>();
            type = owned.get();
            type->outputs = std::move (outputs);
            manager.addAudioDeviceType (std::move (owned));
        }

        juce::String current() const
        {
            auto* device = manager.getCurrentAudioDevice();
            return device != nullptr ? device->getName() : juce::String ("none");
        }

        mutable juce::AudioDeviceManager manager;
        FakeType* type = nullptr;
        DeviceKeeper keeper { manager };
    };
}

struct DeviceTests : juce::UnitTest
{
    DeviceTests() : juce::UnitTest ("Devices") {}

    void runTest() override
    {
        beginTest ("unplugging the output in use moves to the next one");
        {
            Rig rig ({ "Headphones", "Speakers" });
            expect (rig.keeper.check());
            expectEquals (rig.current(), juce::String ("Headphones"));

            rig.type->plug ({ "Speakers" });
            expect (rig.keeper.check());
            expectEquals (rig.current(), juce::String ("Speakers"));
        }

        beginTest ("the only output can be unplugged and plugged back in");
        {
            Rig rig ({ "Headphones" });
            rig.keeper.check();

            rig.type->plug ({});
            expect (! rig.keeper.check());

            rig.type->plug ({ "Headphones" });
            expect (rig.keeper.check());
            expectEquals (rig.current(), juce::String ("Headphones"));
        }

        beginTest ("speakers plugged in after the start are picked up");
        {
            Rig rig ({});
            expect (! rig.keeper.check());

            rig.type->plug ({ "Speakers" });
            expect (rig.keeper.check());
        }

        beginTest ("an output that refuses to open is not retried in a loop");
        {
            Rig rig ({ "Speakers" });
            rig.type->refuses = true;
            expect (! rig.keeper.check());

            const int attempts = rig.type->created;
            expect (! rig.keeper.check());
            expectEquals (rig.type->created, attempts);
        }

        beginTest ("the missing-device warning survives other messages");
        {
            const auto warning = utf8 ("Nie znaleziono urządzenia audio");
            StatusLine status;
            status.setDeviceMissing (true);
            expectEquals (status.text(), warning);

            status.setNote ("Plik uszkodzony");
            expect (status.text().contains (warning));
            expect (status.text().contains ("Plik uszkodzony"));

            status.setNote ({});
            expectEquals (status.text(), warning);

            status.setDeviceMissing (false);
            expectEquals (status.text(), juce::String());
        }
    }
};

static DeviceTests deviceTests;
