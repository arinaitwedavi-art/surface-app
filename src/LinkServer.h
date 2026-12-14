// LinkServer.h - LAN link to the Surface phone app.
//
// Plain TCP, one line per message, UTF-8. The phone connects, receives the
// widget list and live values, and sends commands back. No dependencies.
//
// Host -> phone
//   w <id> <type> <label>        widget definition (type: fader|knob|button|label)
//   v <id> <value>               widget value 0..1
//   m <click> <bpm> <style> <cv> <pv>
//   s <styleIndex> <name>        metronome style list
//   hello <version>
//
// Phone -> host
//   set <id> <value>             move a widget
//   click <0|1>                  metronome on/off
//   bpm <value>
//   style <index>
//   cv <value>  /  pv <value>    click / pattern volume
#pragma once

#include <juce_core/juce_core.h>

#include <atomic>
#include <memory>

namespace surface
{

class LinkServer : private juce::Thread
{
public:
    struct Sink
    {
        std::function<juce::String()> buildSnapshot;          // full state, sent on connect
        std::function<juce::String()> buildUpdate;            // small state, sent at 15 Hz
        std::function<void (const juce::String&)> onCommand;  // one line from the phone
    };

    LinkServer() : juce::Thread ("Surface link") {}
    ~LinkServer() override { stop(); }

    static constexpr int port = 45901;

    void start (Sink newSink)
    {
        sink = std::move (newSink);
        startThread (juce::Thread::Priority::low);
    }

    void stop()
    {
        signalThreadShouldExit();
        stopThread (2000);
    }

    bool isListening() const noexcept { return listening.load(); }

    // queue a line for the connected phone (called from the message thread)
    void send (const juce::String& line)
    {
        const juce::ScopedLock lock (queueLock);

        if (pending.size() < 200)
            pending.add (line);
    }

    static juce::String localAddress()
    {
        juce::String fallback;

        for (const auto& address : juce::IPAddress::getAllAddresses())
        {
            const auto text = address.toString();
            const int first = text.upToFirstOccurrenceOf (".", false, false).getIntValue();

            // skip loopback, "any", link-local and multicast
            if (first == 0 || first == 127 || first >= 224)
                continue;

            if (text.startsWith ("169.254."))
                continue;

            const bool privateRange = text.startsWith ("192.168.")
                                   || text.startsWith ("10.")
                                   || (first == 172 && text.fromFirstOccurrenceOf ("172.", false, false)
                                                           .upToFirstOccurrenceOf (".", false, false)
                                                           .getIntValue() >= 16
                                       && text.fromFirstOccurrenceOf ("172.", false, false)
                                                           .upToFirstOccurrenceOf (".", false, false)
                                                           .getIntValue() <= 31);

            if (privateRange)
                return text;

            if (fallback.isEmpty())
                fallback = text;
        }

        return fallback.isEmpty() ? juce::String ("127.0.0.1") : fallback;
    }

private:
    void run() override
    {
        juce::StreamingSocket server;

        if (! server.createListener (port, "0.0.0.0"))
        {
            juce::Logger::writeToLog ("[surface] link server could not listen on port "
                                      + juce::String (port));
            return;
        }

        listening.store (true);
        juce::Logger::writeToLog ("[surface] link server listening on "
                                  + localAddress() + ":" + juce::String (port));

        std::unique_ptr<juce::StreamingSocket> client;

        while (! threadShouldExit())
        {
            if (client == nullptr)
            {
                client.reset (server.waitForNextConnection());

                if (client != nullptr)
                {
                    juce::Logger::writeToLog ("[surface] phone connected");

                    if (sink.buildSnapshot)
                        writeLine (*client, "hello 1\r\n" + sink.buildSnapshot());
                }
            }

            if (client != nullptr)
            {
                // drain commands
                char buffer[512];
                const int ready = client->waitUntilReady (true, 15);

                if (ready > 0)
                {
                    const int numRead = client->read (buffer, (int) sizeof (buffer) - 1, false);

                    if (numRead > 0)
                    {
                        buffer[numRead] = 0;
                        incoming += juce::String::fromUTF8 (buffer, numRead);

                        while (incoming.contains ("\n"))
                        {
                            const auto line = incoming.upToFirstOccurrenceOf ("\n", false, false).trim();

                            if (line.isNotEmpty() && sink.onCommand)
                                sink.onCommand (line);

                            incoming = incoming.fromFirstOccurrenceOf ("\n", false, false);
                        }
                    }
                    else if (numRead == 0)
                    {
                        juce::Logger::writeToLog ("[surface] phone disconnected");
                        client.reset();
                        incoming.clear();
                    }
                }

                if (client != nullptr)
                {
                    // flush queued lines, then a periodic state update
                    juce::StringArray lines;

                    {
                        const juce::ScopedLock lock (queueLock);
                        lines.swapWith (pending);
                    }

                    for (const auto& line : lines)
                        writeLine (*client, line + "\r\n");

                    if (sink.buildUpdate && ++updateCounter % 4 == 0)
                        writeLine (*client, sink.buildUpdate() + "\r\n");
                }
            }
        }

        client.reset();
        server.close();
        listening.store (false);
    }

    static void writeLine (juce::StreamingSocket& socket, const juce::String& text)
    {
        socket.write (text.toRawUTF8(), (int) text.getNumBytesAsUTF8());
    }

    Sink sink;
    std::atomic<bool> listening { false };
    juce::CriticalSection queueLock;
    juce::StringArray pending;
    juce::String incoming;
    int updateCounter = 0;
};

} // namespace surface
