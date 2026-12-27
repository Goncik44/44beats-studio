#include "ChannelList.h"
#include <algorithm>

namespace
{
    constexpr juce::uint32 addedColours[] = { 0xff55d39a, 0xffff6b6b, 0xff7aa2ff, 0xffe78bd0,
                                              0xff9bd65a, 0xff5ed7d0, 0xffd9a066, 0xffb9c2d0 };
}

ChannelList::ChannelList (Engine& e) : engine (e)
{
    reset();
}

void ChannelList::replace (std::vector<ChannelStrip> strips)
{
    for (int slot = 0; slot < Engine::maxChannels; ++slot)
        engine.clearChannel (slot);                  // notes and sounds of what was there

    all = std::move (strips);
    followTop();
}

void ChannelList::restore (std::vector<ChannelStrip> strips)
{
    all = std::move (strips);

    for (int slot = 0; slot < Engine::maxChannels; ++slot)
        if (indexOfSlot (slot) < 0)
            engine.clearChannel (slot);

    followTop();
}

void ChannelList::followTop()
{
    if (! all.empty())
        engine.setSidechainSource (all.front().slot);
}

void ChannelList::reset()
{
    replace ({ { 0, "Kick",    0xffff8f5e, 80, false, {} },
            { 1, "Clap",    0xfff072a8, 70, false, {} },
            { 2, "Hi-hat",  0xfff5c95a, 50, false, {} },
            { 3, "808",     0xff4fbdf0, 75, false, {} },
            { 4, "Melodia", 0xffa98cf0, 55, false, {} } });

    for (const auto& strip : all)
    {
        engine.setVolume (strip.slot, (float) strip.defaultVolume / 100.0f);
        engine.setCutsItself (strip.slot, strip.slot == 3);      // how an 808 is played
    }
}

int ChannelList::add()
{
    for (int slot = 0; slot < Engine::maxChannels; ++slot)
    {
        if (indexOfSlot (slot) >= 0)
            continue;

        ChannelStrip strip;
        strip.slot = slot;
        strip.name = "Nowy";
        strip.colour = addedColours[(size_t) slot % std::size (addedColours)];
        strip.namedBySound = true;

        engine.clearChannel (slot);
        engine.setVolume (slot, (float) strip.defaultVolume / 100.0f);
        all.push_back (strip);
        followTop();
        return size() - 1;
    }

    return -1;
}

bool ChannelList::remove (int index)
{
    if (index < 0 || index >= size() || size() == 1)
        return false;

    engine.clearChannel (all[(size_t) index].slot);
    all.erase (all.begin() + index);
    followTop();
    return true;
}

void ChannelList::setPlugin (int index, std::shared_ptr<Instrument> instrument,
                             const juce::String& description, const juce::String& name)
{
    if (index < 0 || index >= size())
        return;

    auto& strip = all[(size_t) index];
    strip.sound = juce::File();
    strip.plugin = description;
    strip.pluginState.reset();

    if (strip.namedBySound)
        strip.name = name;

    engine.setInstrument (strip.slot, std::move (instrument));
}

void ChannelList::setSound (int index, const juce::File& file)
{
    if (index < 0 || index >= size())
        return;

    auto& strip = all[(size_t) index];
    strip.sound = file;
    strip.plugin.clear();                        // a channel is one or the other
    strip.pluginState.reset();

    if (strip.namedBySound)
        strip.name = file.getFileNameWithoutExtension();
}

int ChannelList::indexOfSlot (int slot) const
{
    for (int i = 0; i < size(); ++i)
        if (all[(size_t) i].slot == slot)
            return i;

    return -1;
}
