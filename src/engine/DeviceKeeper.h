#pragma once
#include <juce_audio_devices/juce_audio_devices.h>

/** Keeps an output device open. JUCE gives up when the device in use disappears;
    this opens the default one again as soon as the list of outputs changes. */
class DeviceKeeper
{
public:
    explicit DeviceKeeper (juce::AudioDeviceManager& manager) : devices (manager) {}

    /** Call at start and after every change the manager reports.
        Returns true when an output is open. */
    bool check();

private:
    juce::AudioDeviceManager& devices;
    juce::String triedOutputs;
    bool hasTried = false;
};
