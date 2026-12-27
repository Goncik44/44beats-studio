#include <juce_events/juce_events.h>
#include <thread>
#include "remote/Mcp.h"
#include "remote/McpServer.h"
#include "FakeInstrument.h"

struct McpTests : juce::UnitTest
{
    McpTests() : juce::UnitTest ("MCP") {}

    struct Rig
    {
        Engine engine;
        ChannelList channels { engine };
        std::vector<SoundFile> library;
        juce::File folder = juce::File::createTempFile ("mcp");
        juce::Array<juce::File> exported;
        int changes = 0;

        McpHost host { engine, channels,
                       [this] () -> const std::vector<SoundFile>& { return library; },
                       [this] (const juce::File& f) { exported.add (f); f.replaceWithText ("wav"); return juce::Result::ok(); },
                       [this] { return folder; },
                       [this] { ++changes; } };

        Rig()     { folder.createDirectory(); }
        ~Rig()    { folder.deleteRecursively(); }

        juce::var send (const juce::String& message)    { return juce::JSON::parse (handleMcp (message, host)); }

        /** Calls a tool; the text of the answer, with "ERROR: " before a refusal. */
        juce::String call (const juce::String& tool, const juce::String& arguments = "{}")
        {
            const auto answer = send (R"({"jsonrpc":"2.0","id":7,"method":"tools/call","params":{"name":")" + tool
                                      + R"(","arguments":)" + arguments + "}}");
            const auto content = answer["result"]["content"];
            const auto text = content.isArray() ? content[0]["text"].toString() : juce::String ("ERROR: no answer");
            return (bool) answer["result"]["isError"] ? "ERROR: " + text : text;
        }
    };

    static juce::String post (int port, const juce::String& body, const juce::String& extra = {},
                              const juce::String& type = "application/json")
    {
        juce::StreamingSocket socket;

        if (! socket.connect ("127.0.0.1", port, 2000))
            return "no connection";

        const auto request = "POST /mcp HTTP/1.1\r\nHost: 127.0.0.1:" + juce::String (port) + "\r\nContent-Type: " + type
                             + "\r\n" + extra + "Content-Length: " + juce::String ((int) body.getNumBytesAsUTF8())
                             + "\r\n\r\n" + body;
        socket.write (request.toRawUTF8(), (int) request.getNumBytesAsUTF8());

        juce::MemoryOutputStream answer;
        char data[4096];

        while (socket.waitUntilReady (true, 3000) == 1)
        {
            const int read = socket.read (data, sizeof (data), false);

            if (read <= 0)
                break;

            answer.write (data, (size_t) read);
        }

        return answer.toUTF8();
    }

    void runTest() override
    {
        beginTest ("it introduces itself and lists its tools");
        {
            Rig r;
            const auto hello = r.send (R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18"}})");
            expectEquals (hello["result"]["protocolVersion"].toString(), juce::String ("2025-06-18"));
            expect (hello["result"]["capabilities"]["tools"].isObject());
            expectEquals (handleMcp (R"({"jsonrpc":"2.0","method":"notifications/initialized"})", r.host), juce::String());

            const auto list = r.send (R"({"jsonrpc":"2.0","id":2,"method":"tools/list"})")["result"]["tools"];
            expectEquals (list.size(), 8);

            for (int i = 0; i < list.size(); ++i)
                expect (list[i]["name"].toString().isNotEmpty() && list[i]["description"].toString().isNotEmpty()
                        && list[i]["inputSchema"]["type"].toString() == "object");

            expectEquals ((int) r.send (R"({"jsonrpc":"2.0","id":3,"method":"nothing"})")["error"]["code"], -32601);
            expectEquals ((int) r.send ("not json")["error"]["code"], -32700);
        }

        beginTest ("notes replace those of one channel in one pattern, or nothing at all");
        {
            Rig r;
            r.engine.setStep (0, 1, 3, true);
            r.engine.setStep (0, 0, 9, true);
            r.call ("set_notes", R"({"pattern":1,"channel":"Kick","notes":[{"step":1},{"step":5,"pitch":-3,"length":2,"type":"slide"}]})");
            expect (r.engine.getStep (0, 0, 0) && ! r.engine.getStep (0, 0, 9) && r.engine.getStep (0, 1, 3));
            const auto note = r.engine.getNote (0, 0, 4, -3);
            expect (note.has_value() && note->length == 2 && note->type == NoteType::slide);
            expectEquals (r.changes, 1);

            for (const auto* bad : { R"({"pattern":1,"channel":"Kick","notes":[{"step":2},{"step":17}]})",
                                     R"({"pattern":1,"channel":"Kick","notes":[{"step":2,"pitch":13}]})",
                                     R"({"pattern":1,"channel":"Kick","notes":[{"step":2,"type":"zig"}]})",
                                     R"({"pattern":9,"channel":1,"notes":[]})",
                                     R"({"pattern":1,"channel":"Gitara","notes":[]})",
                                     R"({"pattern":1,"channel":0,"notes":[]})" })
                expect (r.call ("set_notes", bad).startsWith ("ERROR"), bad);

            expect (r.engine.getStep (0, 0, 0) && ! r.engine.getStep (0, 0, 1));
            expectEquals (r.changes, 1);
        }

        beginTest ("tempo, pattern, mode, play, playlist and mixer");
        {
            Rig r;
            r.call ("set_transport", R"({"bpm":93,"pattern":2,"mode":"song","playing":true})");
            expect (r.engine.getBpm() == 93.0 && r.engine.getPattern() == 1 && r.engine.isSongMode() && r.engine.isPlaying());
            expect (r.call ("set_transport", R"({"bpm":500,"pattern":3})").startsWith ("ERROR"));
            expectEquals (r.engine.getPattern(), 1);

            r.engine.setClip (4, 9, 0);
            r.call ("set_playlist", R"({"clips":[{"track":1,"bar":1,"pattern":2},{"track":2,"bar":3,"pattern":1}]})");
            expect (r.engine.getClip (0, 0) == 1 && r.engine.getClip (1, 2) == 0 && ! r.engine.getClip (4, 9));
            expect (r.call ("set_playlist", R"({"clips":[{"track":6,"bar":1,"pattern":1}]})").startsWith ("ERROR"));
            expect (r.engine.getClip (0, 0) == 1);

            r.call ("set_mixer", R"({"channel":2,"volume":40,"muted":true,"filter":50,"reverb":true,"sidechain":true,"master_volume":80,"limiter":false})");
            expect (std::abs (r.engine.getVolume (1) - 0.4f) < 0.001f && r.engine.isMuted (1));
            expect (std::abs (r.engine.getFilter (1) - 0.5f) < 0.001f);
            expect (r.engine.hasEffect (1, Effect::reverb) && r.engine.hasEffect (1, Effect::sidechain));
            expect (std::abs (r.engine.getMasterVolume() - 0.8f) < 0.001f && ! r.engine.getLimiter());
            expect (r.call ("set_mixer", R"({"channel":2,"volume":140})").startsWith ("ERROR"));
            expect (std::abs (r.engine.getVolume (1) - 0.4f) < 0.001f);
        }

        beginTest ("the project reads back, with numbers as on screen");
        {
            Rig r;
            r.engine.setStep (1, 0, 0, true);
            r.engine.setClip (0, 0, 1);
            const auto project = juce::JSON::parse (r.call ("get_project"));
            expect (project["channels"].isArray() && project["notes"].isArray() && project["playlist"].isArray());

            if (project["channels"].isArray() && project["notes"].isArray() && project["playlist"].isArray())
            {
            expectEquals ((int) project["channels"].size(), 5);
            expectEquals (project["channels"][0]["name"].toString(), juce::String ("Kick"));
            expectEquals ((int) project["channels"][0]["number"], 1);
            expectEquals ((int) project["notes"][0]["pattern"], 2);
            expectEquals ((int) project["notes"][0]["step"], 1);
            expectEquals ((int) project["playlist"][0]["pattern"], 2);
            expectEquals ((double) project["bpm"], 140.0);
            }
        }

        beginTest ("a plugin channel is reported by the plugin's name");
        {
            Rig r;
            r.channels.setPlugin (4, std::make_shared<FakeInstrument>(), R"(<PLUGIN name="Surge XT"/>)", "Synth");
            const auto project = juce::JSON::parse (r.call ("get_project"));
            expectEquals (project["channels"][4]["plugin"].toString(), juce::String ("Surge XT"));
            expectEquals (project["channels"][0]["plugin"].toString(), juce::String());
        }

        beginTest ("sounds come from the library only");
        {
            Rig r;
            const auto wav = r.folder.getChildFile ("Deep Kick.wav");
            {
                std::unique_ptr<juce::OutputStream> stream = wav.createOutputStream();
                auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions()
                                                                                  .withSampleRate (44100)
                                                                                  .withNumChannels (1)
                                                                                  .withBitsPerSample (16));
                juce::AudioBuffer<float> data (1, 100);
                data.clear();
                data.setSample (0, 0, 0.5f);
                writer->writeFromAudioSampleBuffer (data, 0, 100);
            }
            r.library = { { wav, "Pack/Kicks", "Deep Kick", "pack/kicks deep kick", r.folder } };

            expect (r.call ("find_sounds", R"({"query":"kick deep"})").contains (wav.getFullPathName().replace ("\\", "\\\\")));
            expect (! r.call ("find_sounds", R"({"query":"snare"})").contains ("Deep"));

            const auto quoted = juce::JSON::toString (juce::var (wav.getFullPathName()));
            expect (! r.call ("load_sound", R"({"channel":"Kick","path":)" + quoted + "}").startsWith ("ERROR"));
            expect (r.engine.hasSample (0) && r.channels[0].sound == wav);

            r.call ("load_sound", R"({"channel":"new","path":)" + quoted + "}");
            expect (r.channels.size() == 6 && r.engine.hasSample (r.channels[5].slot));

            const auto other = juce::JSON::toString (juce::var (r.folder.getChildFile ("secret.wav").getFullPathName()));
            expect (r.call ("load_sound", R"({"channel":"Kick","path":)" + other + "}").startsWith ("ERROR"));

            r.channels.setPlugin (4, std::make_shared<FakeInstrument>(), "description", "Synth");
            expect (r.call ("load_sound", R"({"channel":5,"path":)" + quoted + "}").startsWith ("ERROR"));
            expect (r.engine.getInstrument (r.channels[4].slot) != nullptr);
        }

        beginTest ("an export gets a new file, never an old one");
        {
            Rig r;
            r.call ("export_wav", R"({"name":"Bit"})");
            r.call ("export_wav", R"({"name":"Bit"})");
            r.call ("export_wav", R"({"name":"..\\..\\evil"})");
            expectEquals (r.exported.size(), 3);
            expectEquals (r.exported[0].getFileName(), juce::String ("Bit.wav"));
            expect (r.exported[1] != r.exported[0]);

            for (const auto& file : r.exported)
                expect (file.getParentDirectory() == r.folder);
        }

        beginTest ("over a socket on this computer, and not from a web page");
        {
            McpServer server ([] (const juce::String& m) { return m == "note" ? juce::String() : "got " + m; },
                              [] (std::function<void()> work) { work(); });
            expect (server.start (0));
            const int port = server.port();
            expect (port > 0);
            const auto answer = post (port, "hello");
            expect (answer.startsWith ("HTTP/1.1 200") && answer.endsWith ("got hello"), answer);
            expect (post (port, "note").startsWith ("HTTP/1.1 202"));
            expect (post (port, "hello", "Origin: http://evil.example\r\n").startsWith ("HTTP/1.1 403"));
            expect (post (port, "hello", {}, "text/plain").startsWith ("HTTP/1.1 415"));
            server.stop();
            expectEquals (server.port(), 0);
            expectEquals (post (port, "hello"), juce::String ("no connection"));
        }

        beginTest ("the program's own way of handing requests to the window thread");
        {
            const auto* window = juce::MessageManager::getInstance();
            McpServer server ([window] (const juce::String&) { return juce::String (window->isThisTheMessageThread() ? "window" : "other"); });
            expect (server.start (0));
            std::atomic<bool> done { false };
            juce::String answer;
            std::thread client ([&] { answer = post (server.port(), "hi"); done = true; });

            for (int i = 0; i < 500 && ! done; ++i)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (10);

            client.join();
            expect (answer.endsWith ("window"), answer);

            // Switching off while a request waits for a busy window must not hang.
            std::thread waiting ([&] { post (server.port(), "hi"); });
            juce::Thread::sleep (400);
            const auto start = juce::Time::getMillisecondCounter();
            server.stop();
            expect (juce::Time::getMillisecondCounter() - start < 2000);
            waiting.join();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);   // the abandoned one is dropped
        }
    }
};

static McpTests mcpTests;
