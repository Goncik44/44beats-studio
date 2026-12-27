#include "Plugins.h"
#include <cmath>
#include "Text.h"

PluginInstrument::PluginInstrument (std::unique_ptr<juce::AudioPluginInstance> p, const juce::PluginDescription& d)
    : plugin (std::move (p)), details (d)
{
    plugin->disableNonMainBuses();               // one stereo (or mono) output is all we mix
    plugin->setPlayHead (this);
}

PluginInstrument::~PluginInstrument()
{
    plugin->setPlayHead (nullptr);

    if (rate > 0.0)
        plugin->releaseResources();
}

void PluginInstrument::prepare (double sampleRate, int maxBlock)
{
    if (rate > 0.0)
        plugin->releaseResources();

    rate = sampleRate;
    plugin->setRateAndBufferSizeDetails (sampleRate, maxBlock);
    plugin->prepareToPlay (sampleRate, maxBlock);
    buffer.setSize (juce::jmax (2, plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels()), maxBlock);
}

void PluginInstrument::process (juce::AudioBuffer<float>& stereo, juce::MidiBuffer& midi, const Transport& transport) noexcept
{
    // A plugin busy changing its settings stays silent for a block rather than make the sound card wait.
    const juce::ScopedTryLock lock (plugin->getCallbackLock());
    const int length = stereo.getNumSamples();

    if (! lock.isLocked() || plugin->isSuspended() || length > buffer.getNumSamples())
    {
        stereo.clear();
        return;
    }

    now = transport;
    juce::AudioBuffer<float> view (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), length);
    view.clear();
    plugin->processBlock (view, midi);

    const int outputs = plugin->getMainBusNumOutputChannels();

    for (int side = 0; side < stereo.getNumChannels(); ++side)
        if (outputs > 0)
            stereo.copyFrom (side, 0, view, juce::jmin (side, outputs - 1), 0, length);
        else
            stereo.clear (side, 0, length);
}

juce::MemoryBlock PluginInstrument::getState()
{
    juce::MemoryBlock state;
    plugin->getStateInformation (state);
    return state;
}

void PluginInstrument::setState (const juce::MemoryBlock& state)
{
    plugin->setStateInformation (state.getData(), (int) state.getSize());
}

void PluginInstrument::setOffline()
{
    plugin->setNonRealtime (true);
}

juce::Component* PluginInstrument::createEditor()
{
    return plugin->hasEditor() ? plugin->createEditorAndMakeActive() : nullptr;
}

juce::String PluginInstrument::description() const
{
    const auto xml = details.createXml();
    return xml->toString (juce::XmlElement::TextFormat().singleLine().withoutHeader());
}

juce::Optional<juce::AudioPlayHead::PositionInfo> PluginInstrument::getPosition() const
{
    PositionInfo info;
    info.setBpm (now.bpm);
    info.setIsPlaying (now.playing);
    info.setPpqPosition (now.quarters);
    info.setPpqPositionOfLastBarStart (std::floor (now.quarters / 4.0) * 4.0);
    info.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });

    const double seconds = now.quarters * 60.0 / juce::jmax (1.0, now.bpm);
    info.setTimeInSeconds (seconds);
    info.setTimeInSamples ((juce::int64) (seconds * rate));
    return info;
}

//==============================================================================
PluginHost::PluginHost()
{
    manager.addFormat (std::make_unique<juce::VST3PluginFormat>());
}

juce::Array<juce::File> PluginHost::find (const juce::Array<juce::File>& folders)
{
    juce::Array<juce::File> found;

    const std::function<void (const juce::File&, int)> look = [&] (const juce::File& folder, int depth)
    {
        for (const auto& entry : juce::RangedDirectoryIterator (folder, false, "*", juce::File::findFilesAndDirectories))
        {
            const auto file = entry.getFile();

            if (file.hasFileExtension ("vst3"))          // a bundle is a folder; what is inside is its own business
                found.addIfNotAlreadyThere (file);
            else if (file.isDirectory() && depth < 4)
                look (file, depth + 1);
        }
    };

    for (const auto& folder : folders)
        if (folder.isDirectory())
            look (folder, 0);

    std::sort (found.begin(), found.end(), [] (const juce::File& a, const juce::File& b)
    {
        return a.getFileNameWithoutExtension().compareIgnoreCase (b.getFileNameWithoutExtension()) < 0;
    });

    return found;
}

juce::Array<juce::File> PluginHost::systemFolders()
{
    juce::Array<juce::File> folders;
    const auto paths = juce::VST3PluginFormat().getDefaultLocationsToSearch();

    for (int i = 0; i < paths.getNumPaths(); ++i)
        folders.add (paths[i]);

    return folders;
}

std::shared_ptr<PluginInstrument> PluginHost::load (const juce::File& file, juce::String& error)
{
    const auto name = file.getFileNameWithoutExtension();
    juce::OwnedArray<juce::PluginDescription> types;

    if (file.exists())
        manager.getFormat (0)->findAllTypesForFile (types, file.getFullPathName());

    for (const auto* type : types)
        if (type->isInstrument)
            return create (*type, error);

    error = types.isEmpty()
                ? utf8 ("Nie da się wczytać wtyczki ") + name + utf8 (". To musi być działająca wtyczka VST3.")
                : name + utf8 (" to efekt, a nie instrument. Wybierz wtyczkę, która sama gra.");
    return nullptr;
}

namespace
{
    bool read (const juce::String& description, juce::PluginDescription& into)
    {
        const auto xml = juce::parseXML (description);
        return xml != nullptr && into.loadFromXml (*xml);
    }
}

bool PluginHost::samePlugin (const juce::String& description, const juce::String& other)
{
    juce::PluginDescription first, second;

    return read (description, first) && read (other, second)
           && first.pluginFormatName == second.pluginFormatName && first.uniqueId == second.uniqueId;
}

std::shared_ptr<PluginInstrument> PluginHost::restore (const juce::String& description, const juce::MemoryBlock& state,
                                                       juce::String& error, const juce::Array<juce::File>& folders)
{
    juce::PluginDescription details;

    if (! read (description, details))
    {
        error = utf8 ("Zapis wtyczki w projekcie jest uszkodzony.");
        return nullptr;
    }

    const bool absolute = juce::File::isAbsolutePath (details.fileOrIdentifier);
    bool found = absolute && juce::File (details.fileOrIdentifier).exists();

    // Moved, or installed somewhere else: the same file name, holding the same plugin, will do.
    if (! found && absolute)
    {
        const auto name = juce::File (details.fileOrIdentifier).getFileName();

        for (const auto& candidate : find (folders))
        {
            if (found || ! candidate.getFileName().equalsIgnoreCase (name))
                continue;

            juce::OwnedArray<juce::PluginDescription> types;
            manager.getFormat (0)->findAllTypesForFile (types, candidate.getFullPathName());

            for (const auto* type : types)
                if (! found && type->uniqueId == details.uniqueId)
                {
                    details = *type;
                    found = true;
                }
        }
    }

    if (! found)
    {
        error = utf8 ("Brakuje wtyczki ") + details.name + ".";
        return nullptr;
    }

    auto instrument = create (details, error);

    if (instrument != nullptr && state.getSize() > 0)
        instrument->setState (state);

    return instrument;
}

std::shared_ptr<PluginInstrument> PluginHost::create (const juce::PluginDescription& details, juce::String& error)
{
    juce::String reason;
    auto plugin = manager.createPluginInstance (details, 44100.0, 512, reason);

    if (plugin == nullptr)
    {
        error = utf8 ("Nie udało się wczytać wtyczki ") + details.name + ". " + reason;
        return nullptr;
    }

    return std::make_shared<PluginInstrument> (std::move (plugin), details);
}
