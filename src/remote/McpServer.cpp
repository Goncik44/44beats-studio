#include "McpServer.h"

namespace
{
    constexpr int biggestHeader = 16 * 1024, biggestBody = 1024 * 1024;
    constexpr int patience = 5000;                   // ms for a whole request

    void send (juce::StreamingSocket& socket, const juce::String& status, const juce::String& body = {})
    {
        const auto text = "HTTP/1.1 " + status + "\r\n"
                          + (body.isEmpty() ? juce::String() : juce::String ("Content-Type: application/json\r\n"))
                          + "Content-Length: " + juce::String ((int) body.getNumBytesAsUTF8())
                          + "\r\nConnection: close\r\n\r\n" + body;
        socket.write (text.toRawUTF8(), (int) text.getNumBytesAsUTF8());
    }

    int endOfHeader (const juce::MemoryBlock& data)
    {
        const auto* bytes = static_cast<const char*> (data.getData());

        for (size_t i = 3; i < data.getSize(); ++i)
            if (std::memcmp (bytes + i - 3, "\r\n\r\n", 4) == 0)
                return (int) i + 1;

        return -1;
    }
}

McpServer::McpServer (Handler h, Dispatch d) : juce::Thread ("mcp"), handler (std::move (h)), dispatch (std::move (d))
{
    if (dispatch == nullptr)
        dispatch = [] (std::function<void()> work) { juce::MessageManager::callAsync (std::move (work)); };
}

McpServer::~McpServer()
{
    stop();
}

bool McpServer::start (int port)
{
    stop();
    auto opened = std::make_unique<juce::StreamingSocket>();

    if (! opened->createListener (port, "127.0.0.1"))            // never the network
        return false;

    socket = std::move (opened);
    listening = socket->getBoundPort();
    startThread();
    return true;
}

void McpServer::stop()
{
    stopThread (patience + 2000);
    socket = nullptr;
    listening = 0;
}

void McpServer::run()
{
    while (! threadShouldExit())
    {
        if (socket->waitUntilReady (true, 100) != 1)
            continue;

        const std::unique_ptr<juce::StreamingSocket> client (socket->waitForNextConnection());

        if (client == nullptr)
            continue;

        juce::MemoryBlock data;
        const auto deadline = juce::Time::getMillisecondCounter() + (juce::uint32) patience;

        const auto readMore = [this, &client, &data, deadline]
        {
            while (! threadShouldExit() && juce::Time::getMillisecondCounter() < deadline)
            {
                if (client->waitUntilReady (true, 100) != 1)
                    continue;

                char chunk[4096];
                const int read = client->read (chunk, sizeof (chunk), false);

                if (read > 0)
                    data.append (chunk, (size_t) read);

                return read > 0;
            }

            return false;
        };

        int headerSize = -1;

        while ((headerSize = endOfHeader (data)) < 0 && (int) data.getSize() < biggestHeader && readMore()) {}

        if (headerSize < 0)
            continue;

        juce::StringArray lines;
        lines.addLines (juce::String::fromUTF8 (static_cast<const char*> (data.getData()), headerSize));
        juce::StringPairArray fields;                            // names match whatever their case

        for (int i = 1; i < lines.size(); ++i)
            if (lines[i].containsChar (':'))
                fields.set (lines[i].upToFirstOccurrenceOf (":", false, false).trim(),
                            lines[i].fromFirstOccurrenceOf (":", false, false).trim());

        const int length = fields.containsKey ("Content-Length") ? fields["Content-Length"].getIntValue() : 0;

        if (length < 0 || length > biggestBody)
        {
            send (*client, "413 Content Too Large");
            continue;
        }

        if (fields["Expect"].equalsIgnoreCase ("100-continue"))
            client->write ("HTTP/1.1 100 Continue\r\n\r\n", 25);

        while ((int) data.getSize() < headerSize + length && readMore()) {}

        if ((int) data.getSize() < headerSize + length)
            continue;

        const auto host = fields["Host"];
        const auto suffix = ":" + juce::String (listening);

        // A web page in a browser must not reach this: it would send Origin, or another Host name.
        if (fields.containsKey ("Origin") || (host != "127.0.0.1" + suffix && host != "localhost" + suffix))
            send (*client, "403 Forbidden");
        else if (! lines[0].startsWith ("POST "))
            send (*client, "405 Method Not Allowed");
        else if (! lines[0].startsWith ("POST /mcp "))
            send (*client, "404 Not Found");
        else if (! fields["Content-Type"].startsWithIgnoreCase ("application/json"))
            send (*client, "415 Unsupported Media Type");
        else
        {
            struct Pending
            {
                juce::WaitableEvent done;
                juce::String answer;
                std::atomic<bool> abandoned { false };
            };

            const auto pending = std::make_shared<Pending>();
            const auto body = juce::String::fromUTF8 (static_cast<const char*> (data.getData()) + headerSize, length);

            dispatch ([pending, body, call = handler]
            {
                if (! pending->abandoned)
                    pending->answer = call (body);

                pending->done.signal();
            });

            bool answered = false;

            while (! (answered = pending->done.wait (100)) && ! threadShouldExit()) {}

            if (! answered)
                pending->abandoned = true;
            else if (pending->answer.isEmpty())
                send (*client, "202 Accepted");
            else
                send (*client, "200 OK", pending->answer);
        }
    }
}
