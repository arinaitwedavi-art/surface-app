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

#if JUCE_WINDOWS
 #include <winsock2.h>
 #include <iphlpapi.h>
 #pragma comment(lib, "iphlpapi.lib")
#endif

#include <atomic>
#include <memory>
#include <vector>

namespace surface
{

class AndroidLink : private juce::Thread
{
public:
    struct Sink
    {
        std::function<juce::String()> buildLayout;                  // full layout JSON object
        std::function<void (const juce::String& id, float v)> onSet; // phone moved a no-CC widget
        std::function<void (const juce::String& id)> onLearn;       // phone wants to learn a widget
        std::function<void (int ch, int cc, int v)> onCc;           // phone sent a controller move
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

       #if JUCE_WINDOWS
        // JUCE only reports what getaddrinfo returns, which on this machine
        // omitted the Wi-Fi adapter. Ask Windows for every up interface.
        ULONG size = 15000;
        std::vector<BYTE> buffer ((size_t) size);

        auto query = [&buffer, &size] () -> IP_ADAPTER_ADDRESSES*
        {
            auto* addresses = reinterpret_cast<IP_ADAPTER_ADDRESSES*> (buffer.data());
            const auto flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;

            auto status = GetAdaptersAddresses (AF_INET, flags, nullptr, addresses, &size);

            if (status == ERROR_BUFFER_OVERFLOW)
            {
                buffer.resize ((size_t) size);
                addresses = reinterpret_cast<IP_ADAPTER_ADDRESSES*> (buffer.data());
                status = GetAdaptersAddresses (AF_INET, flags, nullptr, addresses, &size);
            }

            return status == NO_ERROR ? addresses : nullptr;
        };

        for (auto* adapter = query(); adapter != nullptr; adapter = adapter->Next)
        {
            if (adapter->OperStatus != IfOperStatusUp)
                continue;

            for (auto* unicast = adapter->FirstUnicastAddress; unicast != nullptr; unicast = unicast->Next)
            {
                if (unicast->Address.lpSockaddr == nullptr
                    || unicast->Address.lpSockaddr->sa_family != AF_INET)
                    continue;

                auto* sin = reinterpret_cast<sockaddr_in*> (unicast->Address.lpSockaddr);
                const auto* bytes = reinterpret_cast<const juce::uint8*> (&sin->sin_addr);

                const juce::String text = juce::String ((int) bytes[0]) + "." + juce::String ((int) bytes[1])
                                        + "." + juce::String ((int) bytes[2]) + "." + juce::String ((int) bytes[3]);

                if (bytes[0] == 0 || bytes[0] == 127 || bytes[0] >= 224)
                    continue;

                if (text.startsWith ("169.254."))
                    continue;

                result.addIfNotAlreadyThere (text);
            }
        }
       #endif

        if (result.isEmpty())
        {
            for (const auto& address : juce::IPAddress::getAllAddresses())
            {
                const auto text = address.toString();
                const int first = text.upToFirstOccurrenceOf (".", false, false).getIntValue();

                if (first == 0 || first == 127 || first >= 224 || text.startsWith ("169.254."))
                    continue;

                result.addIfNotAlreadyThere (text);
            }
        }

        // put home-router addresses first so the first entry is the useful one
        result.sort (true);
        juce::StringArray ordered;

        for (const auto& text : result)
            if (text.startsWith ("192.168."))
                ordered.add (text);

        for (const auto& text : result)
            if (! text.startsWith ("192.168."))
                ordered.add (text);

        if (ordered.isEmpty())
            ordered.add ("127.0.0.1");

        return ordered;
    }

    static juce::String localAddress()
    {
        return allAddresses()[0];
    }


    // queue a line for the phone; false means the queue is full and the line
    // was not taken, so the caller can retry instead of losing the update
    bool send (const juce::String& line)
    {
        const juce::ScopedLock lock (queueLock);

        if (pending.size() >= 400)
            return false;

        pending.add (line);
        return true;
    }

    // confirm a learn to the phone (additive extension: v1 phones ignore it)
    void sendLearned (const juce::String& id, int ch, int cc)
    {
        send ("{\"type\":\"learned\",\"id\":\"" + id + "\",\"ch\":" + juce::String (ch)
              + ",\"cc\":" + juce::String (cc) + "}");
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
                if (threadShouldExit())
                    break;

                // bounded wait so stop() is never stuck in accept
                if (server.waitUntilReady (true, 200) <= 0)
                    continue;

                client.reset (server.waitForNextConnection());
                zeroReads = 0;
                authenticated = false;

                if (client != nullptr)
                {
                    lastTraffic = juce::Time::getMillisecondCounterHiRes();
                    connectTime = lastTraffic;
                    lineBytes.clear();

                    {
                        const juce::ScopedLock lock (queueLock);
                        pending.clear();   // never send the previous phone's backlog
                    }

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

                    // accumulate raw bytes and split on '\n' before decoding,
                    // so a multi-byte character split across reads survives
                    lineBytes.insert (lineBytes.end(), buffer, buffer + numRead);

                    for (;;)
                    {
                        const int newline = indexOfNewline();

                        if (newline < 0)
                        {
                            if (lineBytes.size() > 65536)
                                lineBytes.clear();   // malformed: drop

                            break;
                        }

                        const auto text = juce::String::fromUTF8 (lineBytes.data(), newline);
                        lineBytes.erase (lineBytes.begin(), lineBytes.begin() + newline + 1);

                        const auto line = text.trim();

                        if (line.isNotEmpty())
                            handleLine (*client, line);
                    }
                }
                else if (++zeroReads > 40)
                {
                    juce::Logger::writeToLog ("[surface] android link: client disconnected");
                    client.reset();
                    lineBytes.clear();
                    clientConnected.store (false);
                    continue;
                }
            }

            if (juce::Time::getMillisecondCounterHiRes() - lastTraffic > 15000.0)
            {
                juce::Logger::writeToLog ("[surface] android link: heartbeat timeout");
                client.reset();
                lineBytes.clear();
                clientConnected.store (false);
                continue;
            }

            // an unpaired socket gets five seconds to say hello, then it is gone:
            // otherwise one stray client could hold the single slot forever
            if (! authenticated
                && juce::Time::getMillisecondCounterHiRes() - connectTime > 5000.0)
            {
                juce::Logger::writeToLog ("[surface] android link: unpaired client dropped");
                client.reset();
                lineBytes.clear();
                clientConnected.store (false);
                continue;
            }

            juce::StringArray lines;

            if (authenticated)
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

            // rate limit: five wrong codes per minute, then refuse for a minute
            const double now = juce::Time::getMillisecondCounterHiRes();

            if (now < lockedOutUntil)
            {
                writeLine (socket, R"({"type":"error","code":"bad_code","message":"Too many attempts"})");
                return;
            }

            const auto code = parsed.getProperty ("code", {}).toString();
            const auto sentToken = parsed.getProperty ("token", {}).toString();

            const bool ok = (! token.isEmpty() && sentToken == token) || (code == pairingCode);

            if (! ok)
            {
                if (now - failedWindowStart > 60000.0)
                {
                    failedWindowStart = now;
                    failedAttempts = 0;
                }

                if (++failedAttempts >= 5)
                    lockedOutUntil = now + 60000.0;

                writeLine (socket, R"({"type":"error","code":"bad_code","message":"Wrong pairing code"})");
                juce::Logger::writeToLog ("[surface] android link: bad pairing code");
                return;
            }

            failedAttempts = 0;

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
            // only a paired client may touch the rig
            if (! authenticated)
                return;

            const auto id = parsed.getProperty ("id", {}).toString();
            const double value = (double) parsed.getProperty ("v", 0.0);

            if (id.isNotEmpty())
                sink.onSet (id, (float) value);

            return;
        }

        if (type == "layoutAck" || type == "bye")
            return;

        if (type == "learn" && sink.onLearn)
        {
            if (! authenticated)
                return;

            const auto id = parsed.getProperty ("id", {}).toString();

            if (id.isNotEmpty())
                sink.onLearn (id);

            return;
        }

        if (type == "cc" && sink.onCc)
        {
            if (! authenticated)
                return;

            const int channel = juce::jlimit (1, 16, (int) parsed.getProperty ("ch", 1));
            const int cc = juce::jlimit (0, 127, (int) parsed.getProperty ("cc", 0));
            const int value = juce::jlimit (0, 127, (int) parsed.getProperty ("v", 0));

            sink.onCc (channel, cc, value);
            return;
        }
    }

    int indexOfNewline() const
    {
        const auto size = (int) lineBytes.size();

        for (int i = 0; i < size; ++i)
            if (lineBytes[(size_t) i] == '\n')
                return i;

        return -1;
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
    std::vector<char> lineBytes;
    bool authenticated = false;
    int zeroReads = 0;
    int failedAttempts = 0;
    double failedWindowStart = 0.0;
    double lockedOutUntil = 0.0;
    double connectTime = 0.0;
};

} // namespace surface
