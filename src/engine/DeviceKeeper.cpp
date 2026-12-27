#include "DeviceKeeper.h"

bool DeviceKeeper::check()
{
    if (devices.getCurrentAudioDevice() != nullptr)
    {
        hasTried = false;
        return true;
    }

    juce::String outputs;

    for (auto* type : devices.getAvailableDeviceTypes())
        outputs << type->getTypeName() << ':' << type->getDeviceNames (false).joinIntoString ("|") << ';';

    // Opening sends a change message of its own, so try each list of outputs only once.
    if (hasTried && outputs == triedOutputs)
        return false;

    triedOutputs = outputs;
    devices.initialiseWithDefaultDevices (0, 2);

    const bool open = devices.getCurrentAudioDevice() != nullptr;
    hasTried = ! open;
    return open;
}
