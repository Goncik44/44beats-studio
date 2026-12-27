#pragma once
#include <juce_core/juce_core.h>
#include "ChannelList.h"

/** Loads a plugin from what a project stored; nullptr and a reason when it cannot. */
using PluginMaker = std::function<std::shared_ptr<Instrument> (const juce::String& description,
                                                              const juce::MemoryBlock& state, juce::String& error)>;

/** A project as text (JSON): tempo, channels with their sounds (by path) or plugins, notes and playlist.
    withView adds which pattern and mode were on screen. */
juce::String writeProject (const Engine&, const ChannelList&, bool withView = true);

/** Replaces everything with what the text says. On failure nothing is touched.
    A plugin that cannot be loaded leaves its channel silent, with its settings kept. */
juce::Result readProject (const juce::String& text, Engine&, ChannelList&, const PluginMaker& = {});

/** Which file the project lives in, and whether it changed since it was last saved there. */
class ProjectSession
{
public:
    ProjectSession (Engine&, ChannelList&);

    juce::File file() const                      { return current; }   // empty for a new project
    bool isDirty() const;
    void markSaved();                            // what is there now counts as saved

    juce::Result save (const juce::File&);

    /** Writes the text to a new file and says whether that worked. Tests stand a full disk in here. */
    std::function<bool (const juce::File&, const juce::String&)> writeTemporary;

    PluginMaker makePlugin;                      // for open()
    juce::Result open (const juce::File&);
    void startNew();                             // the five starting channels, no notes

private:
    Engine& engine;
    ChannelList& channels;
    juce::File current;
    juce::String saved;
};
