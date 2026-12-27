#include "Project.h"
#include <set>
#include "Text.h"

namespace
{
    constexpr int formatVersion = 3;                  // 2 added the mixer, 3 plugins
    constexpr const char* appName = "44beats studio";
    constexpr juce::int64 biggestProject = 200 * 1024 * 1024;   // plugins can store a lot

    struct Saved
    {
        ChannelStrip strip;
        float volume = 0.8f, filter = 1.0f;
        bool muted = false, cuts = false;
        std::array<bool, 4> effects {};            // as in mixerNames
    };

    constexpr Effect mixerEffects[] = { Effect::drive, Effect::reverb, Effect::echo, Effect::sidechain };
    constexpr const char* mixerNames[] = { "drive", "reverb", "echo", "sidechain" };

    struct Contents
    {
        double tempo = 140.0;
        int pattern = 0;
        bool song = false, limiter = true;
        float master = 1.0f;
        std::vector<Saved> channels;
        std::vector<std::array<int, 6>> notes;     // pattern, slot, step, pitch, length, type
        std::vector<std::array<int, 3>> clips;     // track, bar, pattern
    };

    bool isWhole (const juce::var& v)              { return v.isInt() || v.isInt64(); }
    bool isNumber (const juce::var& v)             { return isWhole (v) || v.isDouble(); }
    bool isIn (const juce::var& v, int low, int high)
    {
        return isWhole (v) && (juce::int64) v >= low && (juce::int64) v <= high;
    }
    bool isLevel (const juce::var& v)              { return isNumber (v) && (double) v >= 0.0 && (double) v <= 1.0; }

    /** Reads a list of equally long rows of numbers, each within its limits. */
    template <size_t size>
    bool readRows (const juce::var& list, const std::array<std::pair<int, int>, size>& limits,
                   std::vector<std::array<int, size>>& out)
    {
        if (! list.isArray())
            return false;

        for (const auto& item : *list.getArray())
        {
            if (! item.isArray() || item.size() != (int) size)
                return false;

            std::array<int, size> row {};

            for (size_t i = 0; i < size; ++i)
            {
                if (! isIn (item[(int) i], limits[i].first, limits[i].second))
                    return false;

                row[i] = (int) item[(int) i];
            }

            out.push_back (row);
        }

        return true;
    }

    bool readChannels (const juce::var& list, std::vector<Saved>& out, int version)
    {
        if (! list.isArray() || list.size() < 1 || list.size() > Engine::maxChannels)
            return false;

        std::set<int> slots;

        for (const auto& item : *list.getArray())
        {
            const auto& slot = item["slot"];
            const auto& volume = item["volume"];
            const auto& sound = item["sound"];

            if (! isIn (slot, 0, Engine::maxChannels - 1) || ! slots.insert ((int) slot).second
                || ! item["name"].isString() || ! item["colour"].isString() || ! sound.isString()
                || ! isIn (item["defaultVolume"], 0, 100) || ! isNumber (volume)
                || ! item["namedBySound"].isBool() || ! item["muted"].isBool() || ! item["cuts"].isBool())
                return false;

            Saved channel;
            channel.strip.slot = (int) slot;
            channel.strip.name = item["name"].toString();
            channel.strip.colour = (juce::uint32) item["colour"].toString().getHexValue64();
            channel.strip.defaultVolume = (int) item["defaultVolume"];
            channel.strip.namedBySound = (bool) item["namedBySound"];

            // Kept even when the file has gone, so saving again does not lose it.
            if (juce::File::isAbsolutePath (sound.toString()))
                channel.strip.sound = juce::File (sound.toString());

            channel.volume = (float) (double) volume;
            channel.muted = (bool) item["muted"];
            channel.cuts = (bool) item["cuts"];

            if (version >= 3)
            {
                const auto& plugin = item["plugin"];
                const auto& state = item["state"];

                if (! plugin.isString() || ! state.isString())
                    return false;

                channel.strip.plugin = plugin.toString();

                if (channel.strip.plugin.isNotEmpty())
                {
                    if (channel.strip.sound != juce::File()
                        || (state.toString().isNotEmpty() && ! channel.strip.pluginState.fromBase64Encoding (state.toString())))
                        return false;
                }
            }

            if (version >= 2)
            {
                if (! isLevel (item["filter"]))
                    return false;

                channel.filter = (float) (double) item["filter"];

                for (size_t i = 0; i < channel.effects.size(); ++i)
                {
                    if (! item[mixerNames[i]].isBool())
                        return false;

                    channel.effects[i] = (bool) item[mixerNames[i]];
                }
            }

            out.push_back (channel);
        }

        return true;
    }

    juce::Result parse (const juce::String& text, Contents& out)
    {
        const auto damaged = juce::Result::fail (utf8 ("To nie jest projekt 44beats albo plik jest uszkodzony."));
        juce::var root;

        if (juce::JSON::parse (text, root).failed() || root["app"].toString() != appName
            || ! isWhole (root["version"]) || (int) root["version"] < 1)
            return damaged;

        if ((int) root["version"] > formatVersion)
            return juce::Result::fail (utf8 ("Ten projekt zapisała nowsza wersja programu."));

        const auto& tempo = root["tempo"];
        const int version = (int) root["version"];

        if (version >= 2)                                      // older files have no effects
        {
            const auto& master = root["master"];

            if (! isLevel (master["volume"]) || ! master["limiter"].isBool())
                return damaged;

            out.master = (float) (double) master["volume"];
            out.limiter = (bool) master["limiter"];
        }

        if (! isNumber (tempo) || (double) tempo < 60.0 || (double) tempo > 200.0
            || ! readChannels (root["channels"], out.channels, version)
            || ! readRows<6> (root["notes"], { { { 0, Engine::numPatterns - 1 }, { 0, Engine::maxChannels - 1 },
                                                 { 0, Engine::numSteps - 1 }, { Engine::minPitch, Engine::maxPitch },
                                                 { 0, Engine::numSteps }, { 0, (int) NoteType::roll4 } } }, out.notes)
            || ! readRows<3> (root["clips"], { { { 0, Engine::numTracks - 1 }, { 0, Engine::maxBars - 1 },
                                                 { 0, Engine::numPatterns - 1 } } }, out.clips))
            return damaged;

        out.tempo = (double) tempo;

        const auto& view = root["view"];

        if (isIn (view["pattern"], 0, Engine::numPatterns - 1))
            out.pattern = (int) view["pattern"];

        out.song = (bool) view["song"];
        return juce::Result::ok();
    }
}

//==============================================================================
juce::String writeProject (const Engine& engine, const ChannelList& list, bool withView)
{
    auto* root = new juce::DynamicObject();
    const juce::var result (root);

    root->setProperty ("app", appName);
    root->setProperty ("version", formatVersion);
    root->setProperty ("tempo", engine.getBpm());

    if (withView)
    {
        auto* view = new juce::DynamicObject();
        view->setProperty ("pattern", engine.getPattern());
        view->setProperty ("song", engine.isSongMode());
        root->setProperty ("view", juce::var (view));
    }

    juce::Array<juce::var> channels, notes, clips;

    for (const auto& strip : list.strips())
    {
        auto* channel = new juce::DynamicObject();
        channel->setProperty ("slot", strip.slot);
        channel->setProperty ("name", strip.name);
        channel->setProperty ("colour", juce::String::toHexString ((juce::int64) strip.colour));
        channel->setProperty ("defaultVolume", strip.defaultVolume);
        channel->setProperty ("namedBySound", strip.namedBySound);
        channel->setProperty ("sound", strip.sound.getFullPathName());

        // The settings come from the running plugin; one that could not be loaded keeps what it had.
        const auto instrument = strip.plugin.isNotEmpty() ? engine.getInstrument (strip.slot) : nullptr;
        const auto state = instrument != nullptr ? instrument->getState() : strip.pluginState;

        channel->setProperty ("plugin", strip.plugin);
        channel->setProperty ("state", strip.plugin.isNotEmpty() && state.getSize() > 0 ? state.toBase64Encoding()
                                                                                       : juce::String());
        channel->setProperty ("volume", (double) engine.getVolume (strip.slot));
        channel->setProperty ("muted", engine.isMuted (strip.slot));
        channel->setProperty ("cuts", engine.getCutsItself (strip.slot));
        channel->setProperty ("filter", (double) engine.getFilter (strip.slot));

        for (size_t i = 0; i < std::size (mixerEffects); ++i)
            channel->setProperty (mixerNames[i], engine.hasEffect (strip.slot, mixerEffects[i]));
        channels.add (juce::var (channel));

        for (int p = 0; p < Engine::numPatterns; ++p)
            for (int step = 0; step < Engine::numSteps; ++step)
                for (int pitch = Engine::minPitch; pitch <= Engine::maxPitch; ++pitch)
                    if (const auto note = engine.getNote (p, strip.slot, step, pitch))
                        notes.add (juce::Array<juce::var> { p, strip.slot, step, pitch, note->length, (int) note->type });
    }

    for (int track = 0; track < Engine::numTracks; ++track)
        for (int bar = 0; bar < Engine::maxBars; ++bar)
            if (const auto clip = engine.getClip (track, bar))
                clips.add (juce::Array<juce::var> { track, bar, *clip });

    auto* master = new juce::DynamicObject();
    master->setProperty ("volume", (double) engine.getMasterVolume());
    master->setProperty ("limiter", engine.getLimiter());

    root->setProperty ("master", juce::var (master));
    root->setProperty ("channels", channels);
    root->setProperty ("notes", notes);
    root->setProperty ("clips", clips);

    return juce::JSON::toString (result);
}

juce::Result readProject (const juce::String& text, Engine& engine, ChannelList& list, const PluginMaker& makePlugin)
{
    Contents contents;

    // Everything is checked before anything is touched.
    if (const auto result = parse (text, contents); result.failed())
        return result;

    for (int track = 0; track < Engine::numTracks; ++track)
        for (int bar = 0; bar < Engine::maxBars; ++bar)
            engine.removeClip (track, bar);

    std::vector<ChannelStrip> strips;

    for (const auto& channel : contents.channels)
        strips.push_back (channel.strip);

    list.replace (std::move (strips));               // also clears every note

    for (const auto& channel : contents.channels)
    {
        engine.setVolume (channel.strip.slot, channel.volume);
        engine.setMuted (channel.strip.slot, channel.muted);
        engine.setCutsItself (channel.strip.slot, channel.cuts);
        engine.setFilter (channel.strip.slot, channel.filter);

        for (size_t i = 0; i < channel.effects.size(); ++i)
            engine.setEffect (channel.strip.slot, mixerEffects[i], channel.effects[i]);
    }

    for (const auto& channel : contents.channels)
    {
        if (channel.strip.plugin.isEmpty() || makePlugin == nullptr)
            continue;

        juce::String reason;

        if (auto instrument = makePlugin (channel.strip.plugin, channel.strip.pluginState, reason))
        {
            // One silent block, so it knows the tempo: some plugins keep that with their settings,
            // and the project must not look changed the moment it is opened.
            juce::AudioBuffer<float> silent (2, 512);
            juce::MidiBuffer noNotes;
            instrument->prepare (44100.0, 512);
            instrument->process (silent, noNotes, { contents.tempo, false, 0.0 });

            engine.setInstrument (channel.strip.slot, std::move (instrument));
        }
    }

    engine.setMasterVolume (contents.master);
    engine.setLimiter (contents.limiter);

    for (const auto& n : contents.notes)
        engine.setNote (n[0], n[1], n[2], n[3], { n[4], (NoteType) n[5] });

    for (const auto& c : contents.clips)
        engine.setClip (c[0], c[1], c[2]);

    engine.setBpm (contents.tempo);
    engine.setPattern (contents.pattern);
    engine.setSongMode (contents.song);
    engine.setStartBar (0);
    return juce::Result::ok();
}

//==============================================================================
ProjectSession::ProjectSession (Engine& e, ChannelList& c) : engine (e), channels (c)
{
    writeTemporary = [] (const juce::File& file, const juce::String& text)
    {
        juce::FileOutputStream stream (file);

        if (! stream.openedOk() || ! stream.write (text.toRawUTF8(), text.getNumBytesAsUTF8()))
            return false;

        stream.flush();                              // errors show up here, not when it is closed
        return stream.getStatus().wasOk();
    };
}

bool ProjectSession::isDirty() const     { return writeProject (engine, channels, false) != saved; }
void ProjectSession::markSaved()         { saved = writeProject (engine, channels, false); }

juce::Result ProjectSession::save (const juce::File& file)
{
    const auto failed = juce::Result::fail (utf8 ("Nie udało się zapisać: ") + file.getFullPathName());

    if (file.isDirectory() || file.getParentDirectory().createDirectory().failed())
        return failed;

    // Written aside and read back: the old file is given up only for a complete new one.
    const auto text = writeProject (engine, channels);
    const juce::TemporaryFile temporary (file);

    if (! writeTemporary (temporary.getFile(), text) || temporary.getFile().loadFileAsString() != text
        || ! temporary.overwriteTargetFileWithTemporary())
        return failed;

    current = file;
    markSaved();
    return juce::Result::ok();
}

juce::Result ProjectSession::open (const juce::File& file)
{
    if (! file.existsAsFile() || file.getSize() > biggestProject)
        return juce::Result::fail (utf8 ("Nie udało się otworzyć: ") + file.getFullPathName());

    if (const auto result = readProject (file.loadFileAsString(), engine, channels, makePlugin); result.failed())
        return result;

    current = file;
    markSaved();
    return juce::Result::ok();
}

void ProjectSession::startNew()
{
    for (int track = 0; track < Engine::numTracks; ++track)
        for (int bar = 0; bar < Engine::maxBars; ++bar)
            engine.removeClip (track, bar);

    channels.reset();                        // also clears every note
    engine.setBpm (140.0);
    engine.setPattern (0);
    engine.setSongMode (false);
    engine.setStartBar (0);
    engine.setMasterVolume (1.0f);
    engine.setLimiter (true);

    current = juce::File();
    markSaved();
}
