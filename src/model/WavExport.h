#pragma once
#include <juce_core/juce_core.h>
#include "Project.h"

/** Renders the beat into a 24-bit stereo WAV at 44.1 kHz, as the program plays it:
    in SONG mode the whole song once, in PAT mode the chosen pattern four times,
    then the tails ring out. An old file is replaced only by a complete new one. */
juce::Result exportWav (const Engine&, const ChannelList&, const juce::File&, const PluginMaker& = {});
