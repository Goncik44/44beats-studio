#include "DefaultKit.h"

std::array<juce::File, Engine::defaultChannels> defaultKit (const juce::File& drumkits)
{
    const auto pack = drumkits.getChildFile ("free-drum-samples/drum-samples/01-hard-trap");
    const char* names[] = { "kicks/hard-kick-01.wav", "claps/clap-01.wav",
                            "hi-hats/hi-hat-closed-01.wav", "808s/808-bass-sub.wav" };

    std::array<juce::File, Engine::defaultChannels> kit;

    for (int channel = 0; channel < 4; ++channel)
        if (const auto file = pack.getChildFile (names[channel]); file.existsAsFile())
            kit[(size_t) channel] = file;

    return kit;
}
