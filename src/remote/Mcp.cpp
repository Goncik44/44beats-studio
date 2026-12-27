#include "Mcp.h"
#include "browser/FoldCase.h"
#include "engine/SampleLoader.h"
#include "ui/ChannelUse.h"
#include "Text.h"

namespace
{
    constexpr const char* toolList = R"json({"tools":[
{"name":"get_project","description":"The open project: tempo, channels with their sounds and mixer settings, all notes and the playlist. Call this first.",
 "inputSchema":{"type":"object","properties":{}}},
{"name":"set_transport","description":"Tempo (60-200 BPM), the pattern shown and played (1-8), pattern or song mode, and Play/Stop. Give only what should change.",
 "inputSchema":{"type":"object","properties":{"bpm":{"type":"number"},"pattern":{"type":"integer"},"mode":{"type":"string","enum":["pattern","song"]},"playing":{"type":"boolean"}}}},
{"name":"set_notes","description":"Replaces ALL notes of one channel in one pattern (16 steps of a sixteenth each). pitch is semitones -12..12 from the sound's own pitch; length is in steps, 0 lets the whole sound play (right for drums; give plugin channels and 808s a length); type is normal, slide or roll2/roll3/roll4. An empty list clears the channel. The user can take any change back with Ctrl+Z.",
 "inputSchema":{"type":"object","properties":{"pattern":{"type":"integer"},"channel":{"type":["integer","string"],"description":"number or name from get_project"},"notes":{"type":"array","items":{"type":"object","properties":{"step":{"type":"integer"},"pitch":{"type":"integer"},"length":{"type":"integer"},"type":{"type":"string"}},"required":["step"]}}},"required":["pattern","channel","notes"]}},
{"name":"set_playlist","description":"Replaces the whole playlist (the song). Each clip puts a pattern (1-8) on a track (1-5) at a bar (1-128).",
 "inputSchema":{"type":"object","properties":{"clips":{"type":"array","items":{"type":"object","properties":{"track":{"type":"integer"},"bar":{"type":"integer"},"pattern":{"type":"integer"}},"required":["track","bar","pattern"]}}},"required":["clips"]}},
{"name":"set_mixer","description":"Mixer. With channel: volume 0-100, muted, filter 0-100 (100 = open), drive, reverb, echo, sidechain (ducks under the top channel), cut_itself (a new note stops the last, for 808s). Without channel: master_volume 0-100 and limiter.",
 "inputSchema":{"type":"object","properties":{"channel":{"type":["integer","string"]},"volume":{"type":"number"},"muted":{"type":"boolean"},"filter":{"type":"number"},"drive":{"type":"boolean"},"reverb":{"type":"boolean"},"echo":{"type":"boolean"},"sidechain":{"type":"boolean"},"cut_itself":{"type":"boolean"},"master_volume":{"type":"number"},"limiter":{"type":"boolean"}}}},
{"name":"find_sounds","description":"Searches the sound library by words in folder and file names, e.g. 'trap kick'. Returns up to 40 paths for load_sound.",
 "inputSchema":{"type":"object","properties":{"query":{"type":"string"}},"required":["query"]}},
{"name":"load_sound","description":"Loads a sound from find_sounds onto a channel, or onto a new channel with channel \"new\". A channel holding a plugin is left alone.",
 "inputSchema":{"type":"object","properties":{"channel":{"type":["integer","string"]},"path":{"type":"string"}},"required":["channel","path"]}},
{"name":"export_wav","description":"Exports what Play plays (the pattern four times, or the whole song) to a new WAV file in the Music folder.",
 "inputSchema":{"type":"object","properties":{"name":{"type":"string"}}}}
]})json";

    constexpr const char* typeNames[] = { "normal", "slide", "roll2", "roll3", "roll4" };
    constexpr const char* effectNames[] = { "drive", "reverb", "echo", "sidechain" };   // by Effect

    struct Refused { juce::String why; };

    /** A whole number in range, or the fallback when absent; -1000 as fallback means required. */
    int whole (const juce::var& from, const char* name, int low, int high, int fallback = -1000)
    {
        const auto& value = from[name];

        if (value.isVoid() && fallback != -1000)
            return fallback;

        const double number = (double) value;

        if (! (value.isInt() || value.isInt64() || value.isDouble())
            || number < low || number > high || std::floor (number) < number)
            throw Refused { juce::String (name) + " must be a whole number from " + juce::String (low) + " to " + juce::String (high) };

        return (int) number;
    }

    bool flag (const juce::var& value, const char* name)
    {
        if (! value.isBool())
            throw Refused { juce::String (name) + " must be true or false" };

        return value;
    }

    juce::Array<juce::var> items (const juce::var& from, const char* name)
    {
        if (const auto* list = from[name].getArray())
            return *list;

        throw Refused { juce::String (name) + " must be a list" };
    }

    int channelIndex (const juce::var& value, const ChannelList& channels)
    {
        if (value.isString())
            for (int i = 0; i < channels.size(); ++i)
                if (channels[i].name.equalsIgnoreCase (value.toString()))
                    return i;

        if ((value.isInt() || value.isInt64() || value.isDouble()) && (int) value >= 1 && (int) value <= channels.size())
            return (int) value - 1;

        throw Refused { "No such channel; get_project lists them" };
    }

    juce::var object (std::initializer_list<std::pair<const char*, juce::var>> fields)
    {
        auto* result = new juce::DynamicObject();

        for (const auto& [name, value] : fields)
            result->setProperty (name, value);

        return result;
    }

    juce::String getProject (McpHost& host)
    {
        auto& engine = host.engine;
        juce::Array<juce::var> channels, notes, playlist;

        for (int i = 0; i < host.channels.size(); ++i)
        {
            const auto& strip = host.channels[i];
            const int slot = strip.slot;
            juce::Array<juce::var> effects;

            for (int e = 0; e < 4; ++e)
                if (engine.hasEffect (slot, (Effect) e))
                    effects.add (effectNames[e]);

            const auto use = holds (engine, strip);
            channels.add (object ({ { "number", i + 1 }, { "name", strip.name },
                                    { "sound", use == Holds::sound ? strip.sound.getFileName() : juce::String() },
                                    { "plugin", use == Holds::plugin || use == Holds::missingPlugin ? pluginName (strip) : juce::String() },
                                    { "volume", juce::roundToInt (engine.getVolume (slot) * 100.0f) },
                                    { "muted", engine.isMuted (slot) },
                                    { "cut_itself", engine.getCutsItself (slot) },
                                    { "filter", juce::roundToInt (engine.getFilter (slot) * 100.0f) },
                                    { "effects", effects } }));

            for (int p = 0; p < Engine::numPatterns; ++p)
                for (int step = 0; step < Engine::numSteps; ++step)
                    for (int pitch = Engine::minPitch; pitch <= Engine::maxPitch; ++pitch)
                        if (const auto note = engine.getNote (p, slot, step, pitch))
                            notes.add (object ({ { "pattern", p + 1 }, { "channel", i + 1 }, { "step", step + 1 },
                                                 { "pitch", pitch }, { "length", note->length },
                                                 { "type", typeNames[(int) note->type] } }));
        }

        for (int track = 0; track < Engine::numTracks; ++track)
            for (int bar = 0; bar < Engine::maxBars; ++bar)
                if (const auto clip = engine.getClip (track, bar))
                    playlist.add (object ({ { "track", track + 1 }, { "bar", bar + 1 }, { "pattern", *clip + 1 } }));

        return juce::JSON::toString (object ({ { "bpm", engine.getBpm() }, { "pattern", engine.getPattern() + 1 },
                                               { "mode", engine.isSongMode() ? "song" : "pattern" },
                                               { "playing", engine.isPlaying() },
                                               { "master_volume", juce::roundToInt (engine.getMasterVolume() * 100.0f) },
                                               { "limiter", engine.getLimiter() },
                                               { "channels", channels }, { "notes", notes }, { "playlist", playlist } }),
                                     true);
    }

    juce::String setTransport (const juce::var& args, McpHost& host)
    {
        auto& engine = host.engine;
        const auto has = [&args] (const char* name) { return ! args[name].isVoid(); };

        // Everything is checked before anything changes.
        const double bpm = has ("bpm") ? (double) whole (args, "bpm", 60, 200) : engine.getBpm();
        const int pattern = whole (args, "pattern", 1, Engine::numPatterns, engine.getPattern() + 1) - 1;
        const auto mode = args["mode"].toString();

        if (has ("mode") && mode != "pattern" && mode != "song")
            throw Refused { "mode must be pattern or song" };

        const bool playing = has ("playing") ? flag (args["playing"], "playing") : engine.isPlaying();

        engine.setBpm (bpm);
        engine.setPattern (pattern);

        if (has ("mode"))
            engine.setSongMode (mode == "song");

        engine.setPlaying (playing);
        host.changed();
        return "Done";
    }

    juce::String setNotes (const juce::var& args, McpHost& host)
    {
        const int pattern = whole (args, "pattern", 1, Engine::numPatterns) - 1;
        const int slot = host.channels[channelIndex (args["channel"], host.channels)].slot;

        struct Placed { int step, pitch; Note note; };
        std::vector<Placed> placed;

        for (const auto& item : items (args, "notes"))
        {
            const auto name = item["type"].isVoid() ? juce::String ("normal") : item["type"].toString();
            const auto type = std::find_if (std::begin (typeNames), std::end (typeNames),
                                            [&name] (const char* known) { return name == known; });

            if (type == std::end (typeNames))
                throw Refused { "type must be normal, slide, roll2, roll3 or roll4" };

            placed.push_back ({ whole (item, "step", 1, Engine::numSteps) - 1,
                                whole (item, "pitch", Engine::minPitch, Engine::maxPitch, 0),
                                { whole (item, "length", 0, Engine::numSteps, 0), (NoteType) (type - std::begin (typeNames)) } });
        }

        for (int step = 0; step < Engine::numSteps; ++step)
            for (int pitch = Engine::minPitch; pitch <= Engine::maxPitch; ++pitch)
                host.engine.removeNote (pattern, slot, step, pitch);

        for (const auto& p : placed)
            host.engine.setNote (pattern, slot, p.step, p.pitch, p.note);

        host.changed();
        return juce::String ((int) placed.size()) + " notes set";
    }

    juce::String setPlaylist (const juce::var& args, McpHost& host)
    {
        struct Clip { int track, bar, pattern; };
        std::vector<Clip> clips;

        for (const auto& item : items (args, "clips"))
            clips.push_back ({ whole (item, "track", 1, Engine::numTracks) - 1,
                               whole (item, "bar", 1, Engine::maxBars) - 1,
                               whole (item, "pattern", 1, Engine::numPatterns) - 1 });

        for (int track = 0; track < Engine::numTracks; ++track)
            for (int bar = 0; bar < Engine::maxBars; ++bar)
                host.engine.removeClip (track, bar);

        for (const auto& clip : clips)
            host.engine.setClip (clip.track, clip.bar, clip.pattern);

        host.changed();
        return juce::String ((int) clips.size()) + " clips placed";
    }

    juce::String setMixer (const juce::var& args, McpHost& host)
    {
        auto& engine = host.engine;
        const int slot = args["channel"].isVoid() ? -1
                                                  : host.channels[channelIndex (args["channel"], host.channels)].slot;
        std::vector<std::function<void()>> changes;              // applied once all of them have been checked

        const auto percent = [&args] (const char* name) { return (float) whole (args, name, 0, 100) / 100.0f; };
        const auto given = [&args, slot] (const char* name, bool ofChannel)
        {
            if (args[name].isVoid())
                return false;

            if (ofChannel && slot < 0)
                throw Refused { juce::String (name) + " needs a channel" };

            return true;
        };

        if (given ("volume", true))      changes.push_back ([&engine, slot, v = percent ("volume")] { engine.setVolume (slot, v); });
        if (given ("filter", true))      changes.push_back ([&engine, slot, v = percent ("filter")] { engine.setFilter (slot, v); });
        if (given ("muted", true))       changes.push_back ([&engine, slot, v = flag (args["muted"], "muted")] { engine.setMuted (slot, v); });

        if (given ("cut_itself", true))
            changes.push_back ([&engine, slot, v = flag (args["cut_itself"], "cut_itself")] { engine.setCutsItself (slot, v); });

        for (int e = 0; e < 4; ++e)
            if (given (effectNames[e], true))
                changes.push_back ([&engine, slot, e, v = flag (args[effectNames[e]], effectNames[e])]
                                   { engine.setEffect (slot, (Effect) e, v); });

        if (given ("master_volume", false))
            changes.push_back ([&engine, v = percent ("master_volume")] { engine.setMasterVolume (v); });

        if (given ("limiter", false))
            changes.push_back ([&engine, v = flag (args["limiter"], "limiter")] { engine.setLimiter (v); });

        for (const auto& change : changes)
            change();

        host.changed();
        return "Done";
    }

    juce::String findSounds (const juce::var& args, McpHost& host)
    {
        const auto words = juce::StringArray::fromTokens (foldCase (args["query"].toString()), true);
        juce::Array<juce::var> found;

        for (const auto& sound : host.sounds())
        {
            bool all = true;

            for (const auto& word : words)
                all = all && sound.key.contains (word);

            if (all)
                found.add (object ({ { "path", sound.file.getFullPathName() } }));

            if (found.size() == 40)
                break;
        }

        return juce::JSON::toString (juce::var (found), true);
    }

    juce::String loadSound (const juce::var& args, McpHost& host)
    {
        // Only what the library lists: no other file on this computer can be named.
        const auto path = args["path"].toString();
        const auto& library = host.sounds();
        const auto sound = std::find_if (library.begin(), library.end(),
                                         [&path] (const SoundFile& s) { return s.file.getFullPathName() == path; });

        if (sound == library.end())
            throw Refused { "Not a sound of the library; take a path from find_sounds" };

        const bool fresh = args["channel"].toString() == "new";
        int index = fresh ? -1 : channelIndex (args["channel"], host.channels);

        if (! fresh)
        {
            const auto use = holds (host.engine, host.channels[index]);

            if (use == Holds::plugin || use == Holds::missingPlugin)
                throw Refused { "That channel holds a plugin; use another one or \"new\"" };
        }

        std::shared_ptr<const Sample> sample;

        if (const auto result = loadSample (sound->file, sample); result.failed())
            throw Refused { result.getErrorMessage() };

        if (fresh)
            index = host.channels.add();

        if (index < 0)
            throw Refused { "All 16 channels are taken" };

        const int slot = host.channels[index].slot;

        if (host.forgetPending != nullptr)
            host.forgetPending (slot);

        host.engine.setSample (slot, std::move (sample));
        host.channels.setSound (index, sound->file);
        host.changed();
        return "Loaded on channel " + juce::String (index + 1) + " (" + host.channels[index].name + ")";
    }

    juce::String exportSong (const juce::var& args, McpHost& host)
    {
        auto name = juce::File::createLegalFileName (args["name"].toString()).trim();

        if (name.isEmpty())
            name = "44beats";

        const auto folder = host.exportFolder();

        if (! folder.createDirectory())
            throw Refused { "Cannot create " + folder.getFullPathName() };

        auto file = folder.getChildFile (name + ".wav");

        if (file.exists())
            file = file.getNonexistentSibling();

        if (const auto result = host.exportWav (file); result.failed())
            throw Refused { result.getErrorMessage() };

        return "Saved " + file.getFullPathName();
    }

    juce::String runTool (const juce::String& name, const juce::var& args, McpHost& host)
    {
        if (name == "get_project")      return getProject (host);
        if (name == "set_transport")    return setTransport (args, host);
        if (name == "set_notes")        return setNotes (args, host);
        if (name == "set_playlist")     return setPlaylist (args, host);
        if (name == "set_mixer")        return setMixer (args, host);
        if (name == "find_sounds")      return findSounds (args, host);
        if (name == "load_sound")       return loadSound (args, host);
        if (name == "export_wav")       return exportSong (args, host);

        throw Refused { "No such tool: " + name };
    }

    juce::String reply (const juce::var& id, const char* field, const juce::var& value)
    {
        return juce::JSON::toString (object ({ { "jsonrpc", "2.0" }, { "id", id }, { field, value } }), true);
    }

    juce::String error (const juce::var& id, int code, const juce::String& message)
    {
        return reply (id, "error", object ({ { "code", code }, { "message", message } }));
    }
}

juce::String handleMcp (const juce::String& message, McpHost& host)
{
    juce::var request;

    if (juce::JSON::parse (message, request).failed() || ! request.isObject())
        return error ({}, -32700, "Not a JSON object");

    const auto method = request["method"].toString();
    const auto id = request["id"];

    if (id.isVoid())
        return {};                                   // a notification wants no answer

    if (method == "initialize")
    {
        const auto asked = request["params"]["protocolVersion"].toString();
        return reply (id, "result",
                      object ({ { "protocolVersion", asked.isNotEmpty() ? asked : juce::String ("2025-06-18") },
                                { "capabilities", object ({ { "tools", object ({}) } }) },
                                { "serverInfo", object ({ { "name", "44beats-studio" }, { "version", "0.1.0" } }) } }));
    }

    if (method == "ping")
        return reply (id, "result", object ({}));

    if (method == "tools/list")
        return reply (id, "result", juce::JSON::parse (juce::String::fromUTF8 (toolList)));

    if (method == "tools/call")
    {
        juce::String text;
        bool failed = false;

        try
        {
            text = runTool (request["params"]["name"].toString(), request["params"]["arguments"], host);
        }
        catch (const Refused& refused)
        {
            text = refused.why;
            failed = true;
        }

        return reply (id, "result",
                      object ({ { "content", juce::Array<juce::var> { object ({ { "type", "text" }, { "text", text } }) } },
                                { "isError", failed } }));
    }

    return error (id, -32601, "Unknown method");
}
