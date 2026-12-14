// AndroidLink.h - desktop side of the Surface <-> MIDI Surface link (protocol v1).
//
// Contract: midi-surface/LINK-PROTOCOL.md. Raw TCP, IPv4 LAN, UTF-8, one JSON
// object per line, port 47832. The desktop is the server.
//
// Pairing: the phone sends {"type":"hello","protocol":1,"code":"123456"} and
// receives {"type":"welcome",...} plus a {"type":"layout",...}. It then keeps a
// token for reconnects. Heartbeat: phone pings every 5 s, we pong.
#pragma once

#include <juce_core/juce_core.h>

#include <atomic>
#include <memory>

namespace surface
{

class AndroidLink : private juce::Thread
{
public:
    struct Sink
    {
        std::function<juce::String()> buildLayout;                  // full layout JSON object
        std::function<void (const juce::String& id, float v)> onSet; // phone moved a no-CC widget
    };

    AndroidLink() : juce::Thread ("Surface android link") {}
    ~AndroidLink() override { stop(); }

    static constexpr int port = 47832;

    void start (Sink newSink)
    {
        sink = std::move (newSink);
        pairingCode = juce::String (juce::Random::getSystemRandom().nextInt (900000) + 100000);
        lastPairingCode() = pairingCode;
        token = juce::String::toHexString (juce::Random::getSystemRandom().nextInt64())
                    .paddedLeft ('0', 16);
        startThread (juce::Thread::Priority::low);
    }

    void stop()
    {
        signalThreadShouldExit();
        stopThread (2000);
    }

    bool hasClient() const noexcept { return clientConnected.load(); }
    juce::String getPairingCode() const { return pairingCode; }

    // the code shown in Settings; set when the server starts
    static juce::String& lastPairingCode() { static juce::String code; return code; }
    int getRevision() const noexcept { return revision.load(); }

    void bumpRevision() noexcept { revision.fetch_add (1); }

    static juce::StringArray allAddresses()
    {
        juce::StringArray result;

        for (const auto& address : juce::IPAddress::getAllAddresses())
        {
            const auto text = address.toString();
            const int first = text.upToFirstOccurrenceOf (".", false, false).getIntValue();

            if (first == 0 || first == 127 || first >= 224 || text.startsWith ("169.254."))
                continue;

            result.addIfNotAlreadyThere (text);
        }

        if (result.isEmpty())
            result.add ("127.0.0.1");

        return result;
    }

    static juce::String localAddress()
    {
        juce::String best192, best10, best172, fallback;

        for (const auto& address : juce::IPAddress::getAllAddresses())
        {
            const auto text = address.toString();
            const int first = text.upToFirstOccurrenceOf (".", false, false).getIntValue();

            if (first == 0 || first == 127 || first >= 224 || text.startsWith ("169.254."))
                continue;

            if (text.startsWith ("192.168.")) { if (best192.isEmpty()) best192 = text; }
            else if (text.startsWith ("10.")) { if (best10.isEmpty()) best10 = text; }
            else if (first == 172)
            {
                const int second = text.fromFirstOccurrenceOf ("172.", false, false)
                                       .upToFirstOccurrenceOf (".", false, false).getIntValue();

                if (second >= 16 && second <= 31 && best172.isEmpty())
                    best172 = text;
            }
            else if (fallback.isEmpty()) fallback = text;
        }

        if (best192.isNotEmpty()) return best192;
        if (best10.isNotEmpty()) return best10;
        if (best172.isNotEmpty()) return best172;
        return fallback.isEmpty() ? juce::String ("127.0.0.1") : fallback;
    }

    // queue a line for the phone
    void send (const juce::String& line)
    {
        const juce::ScopedLock lock (queueLock);

        if (pending.size() < 400)
            pending.add (line);
    }

private:
    void run() override
    {
        juce::StreamingSocket server;

        if (! server.createListener (port, "0.0.0.0"))
        {
            juce::Logger::writeToLog ("[surface] android link could not listen on "
                                      + juce::String (port));
            return;
        }

        juce::Logger::writeToLog ("[surface] android link on " + allAddresses().joinIntoString (" / ")
                                  + " port " + juce::String (port) + " code " + pairingCode);

        std::unique_ptr<juce::StreamingSocket> client;
        double lastTraffic = juce::Time::getMillisecondCounterHiRes();

        while (! threadShouldExit())
        {
            if (client == nullptr)
            {
                client.reset (server.waitForNextConnection());
                zeroReads = 0;
                authenticated = false;

                if (client != nullptr)
                {
                    lastTraffic = juce::Time::getMillisecondCounterHiRes();
                    juce::Logger::writeToLog ("[surface] android link: client connected");
                }
            }

            if (client == nullptr)
                continue;

            const int ready = client->waitUntilReady (true, 15);

            if (ready > 0)
            {
                char buffer[2048];
                const int numRead = client->read (buffer, (int) sizeof (buffer) - 1, false);

                if (numRead > 0)
                {
                    zeroReads = 0;
                    lastTraffic = juce::Time::getMillisecondCounterHiRes();
                    buffer[numRead] = 0;
                    incoming += juce::String::fromUTF8 (buffer, numRead);

                    while (incoming.contains ("\n"))
                    {
                        const auto line = incoming.upToFirstOccurrenceOf ("\n", false, false).trim();
                        incoming = incoming.fromFirstOccurrenceOf ("\n", false, false);

                        if (line.isNotEmpty())
                            handleLine (*client, line);
                    }
                }
                else if (++zeroReads > 40)
                {
                    juce::Logger::writeToLog ("[surface] android link: client disconnected");
                    client.reset();
                    incoming.clear();
                    clientConnected.store (false);
                    continue;
                }
            }

            if (juce::Time::getMillisecondCounterHiRes() - lastTraffic > 15000.0)
            {
                juce::Logger::writeToLog ("[surface] android link: heartbeat timeout");
                client.reset();
                incoming.clear();
                clientConnected.store (false);
                continue;
            }

            juce::StringArray lines;

            {
                const juce::ScopedLock lock (queueLock);
                lines.swapWith (pending);
            }

            for (const auto& line : lines)
                writeLine (*client, line);

            clientConnected.store (authenticated);
        }

        client.reset();
        server.close();
        clientConnected.store (false);
    }

    void handleLine (juce::StreamingSocket& socket, const juce::String& line)
    {
        auto parsed = juce::JSON::parse (line);

        if (! parsed.isObject())
            return;

        const auto type = parsed.getProperty ("type", {}).toString();

        if (type == "hello")
        {
            const int protocol = (int) parsed.getProperty ("protocol", 0);

            if (protocol != 1)
            {
                writeLine (socket, R"({"type":"error","code":"protocol","message":"Protocol mismatch"})");
                return;
            }

            const auto code = parsed.getProperty ("code", {}).toString();
            const auto sentToken = parsed.getProperty ("token", {}).toString();

            const bool ok = (! token.isEmpty() && sentToken == token) || (code == pairingCode);

            if (! ok)
            {
                writeLine (socket, R"({"type":"error","code":"bad_code","message":"Wrong pairing code"})");
                juce::Logger::writeToLog ("[surface] android link: bad pairing code");
                return;
            }

            authenticated = true;
            clientConnected.store (true);

            juce::DynamicObject::Ptr welcome (new juce::DynamicObject());
            welcome->setProperty ("type", "welcome");
            welcome->setProperty ("protocol", 1);
            welcome->setProperty ("server", "Surface");
            welcome->setProperty ("rig", juce::String());
            welcome->setProperty ("token", token);
            welcome->setProperty ("revision", (int) revision.load());

            writeLine (socket, juce::JSON::toString (juce::var (welcome.get()), true));

            if (sink.buildLayout)
                writeLine (socket, sink.buildLayout());

            juce::Logger::writeToLog ("[surface] android link: phone paired");
            return;
        }

        if (type == "ping")
        {
            juce::DynamicObject::Ptr pong (new juce::DynamicObject());
            pong->setProperty ("type", "pong");
            pong->setProperty ("t", parsed.getProperty ("t", 0));
            writeLine (socket, juce::JSON::toString (juce::var (pong.get()), true));
            return;
        }

        if (type == "set" && sink.onSet)
        {
            const auto id = parsed.getProperty ("id", {}).toString();
            const double value = (double) parsed.getProperty ("v", 0.0);

            if (id.isNotEmpty())
                sink.onSet (id, (float) value);

            return;
        }

        if (type == "layoutAck" || type == "bye")
            return;
    }

    static void writeLine (juce::StreamingSocket& socket, const juce::String& line)
    {
        if (! socket.isConnected())
            return;

        const auto text = line + "\n";
        socket.write (text.toRawUTF8(), (int) text.getNumBytesAsUTF8());
    }

    Sink sink;
    std::atomic<bool> clientConnected { false };
    std::atomic<int> revision { 1 };
    juce::String pairingCode, token;
    juce::CriticalSection queueLock;
    juce::StringArray pending;
    juce::String incoming;
    bool authenticated = false;
    int zeroReads = 0;
};

} // namespace surface
