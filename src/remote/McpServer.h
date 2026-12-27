#pragma once
#include <juce_events/juce_events.h>
#include <functional>

/** MCP over HTTP for programs on this computer only. */
class McpServer : private juce::Thread
{
public:
    static constexpr int defaultPort = 47844;

    using Handler = std::function<juce::String (const juce::String&)>;
    using Dispatch = std::function<void (std::function<void()>)>;   // runs it where the handler belongs

    McpServer (Handler, Dispatch = {});                             // by default on the message thread
    ~McpServer() override;

    bool start (int port = defaultPort);                            // 0: any free port (tests)
    void stop();
    int port() const                                 { return listening; }   // 0 when off

private:
    void run() override;

    Handler handler;
    Dispatch dispatch;
    std::unique_ptr<juce::StreamingSocket> socket;
    int listening = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (McpServer)
};
