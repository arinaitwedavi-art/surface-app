// AndroidLink.h - desktop side of the Surface <-> MIDI Surface link (protocol v1 + v1.1 additions).
//
// Contract: midi-surface/LINK-PROTOCOL.md. Raw TCP, IPv4 LAN, UTF-8, one JSON
// object per line, port 47832. The desktop is the server. The phone is the client.
//
// Pairing: the desktop rotates a short-lived 6-digit code every
// pairingLifetimeSeconds; the phone can scan it from the "Connect phone" QR
// (never a permanent token) or type it together with the address. On success
// the desktop returns a persistent token that the phone stores for reconnects.
// Heartbeat: phone pings every 5 s, we pong.
//
// Additive v1 fields understood here:
//   hello  {..., "values":"link"}  - the phone carries all control values over TCP
//   welcome {..., "serverName", "serverId"} - identifies the paired desktop
// UDP discovery (optional, port 47833): {"type":"discover","protocol":1} ->
//   {"type":"surface","protocol":1,"name":...,"port":47832,"serverId":...}
#pragma once

#include <juce_core/juce_core.h>

#if JUCE_WINDOWS
 #include <winsock2.h>
 #include <ws2tcpip.h>
 #include <iphlpapi.h>
 #pragma comment(lib, "iphlpapi.lib")
#endif

#include <atomic>
#include <cmath>
#include <map>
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
        std::function<void (const juce::String& id, float v)> onSet; // phone moved a widget
        std::function<void (const juce::String& id)> onLearn;       // phone wants to learn a widget
        std::function<void (int ch, int cc, int v)> onCc;           // phone sent a controller move
        std::function<void (int ch, int v)> onMod;                  // phone mod wheel (CC1)
        std::function<void (int ch, int v)> onPitch;                // phone pitch bend (0..16383)
        std::function<void (int ch, int v)> onExpression;           // phone expression (CC11)
        std::function<void (int ch, int note, int vel)> onNoteOn;   // phone tiny piano key down
        std::function<void (int ch, int note)> onNoteOff;           // phone tiny piano key up
        std::function<void (int mode)> onFineFaders;                // phone changed fine-fader mode
        std::function<int()> getFineFaders;                         // current fine-fader mode sent in welcome
        std::function<void (int semitones)> onTranspose;            // phone changed MIDI transpose
        std::function<int()> getTranspose;                          // current transpose sent in welcome
        std::function<void (bool on, double bpm)> onMetronome;      // phone changed click / BPM
        std::function<void (const juce::String& style, double clickVolume, double patternVolume, bool patternEnabled)> onMetronomeSettings;
        std::function<bool()> getMetronomeOn;
        std::function<double()> getMetronomeBpm;
        std::function<juce::String()> getMetronomeStyle;
        std::function<juce::StringArray()> getMetronomeStyles;
        std::function<double()> getClickVolume;
        std::function<double()> getPatternVolume;
        std::function<bool()> isPatternEnabled;
        // Rhythm state (additive, v1 protocol): cached JSON lines ready to send.
        std::function<juce::String()> buildRhythmState;    // {"type":"rhythm",...}
        std::function<juce::String()> buildRhythmLibrary;  // {"type":"rhythmLibrary",...}
        std::function<void (const juce::String&)> onRhythm; // phone sent a rhythm action line
    };

    AndroidLink() : juce::Thread ("Surface android link")
    {
        loadStore();
        refreshPairingCode();
    }

    ~AndroidLink() override { stop(); }

    static constexpr int port = 47832;
    static constexpr int discoveryPort = 47833;
    static constexpr int pairingLifetimeSeconds = 120;

    void start (Sink newSink)
    {
        sink = std::move (newSink);
        loadStore();
        refreshPairingCode();
        startThread (juce::Thread::Priority::low);
    }

    void stop()
    {
        signalThreadShouldExit();
        stopThread (2000);
    }

    bool hasClient() const noexcept { return clientConnected.load(); }
    bool clientUsesLinkValues() const noexcept { return valuesOverLink.load(); }

    juce::String getServerId() const
    {
        const juce::ScopedLock lock (stateLock);
        return serverId;
    }

    juce::String getServerName() const
    {
        const juce::ScopedLock lock (stateLock);
        return serverName;
    }

    juce::String getPairingCode() const
    {
        const juce::ScopedLock lock (stateLock);
        ensureCodeCurrentLocked();
        return pairingCode;
    }

    int getPairingSecondsLeft() const
    {
        const juce::ScopedLock lock (stateLock);
        ensureCodeCurrentLocked();
        return (int) juce::jmax<juce::int64> (0, (juce::int64) std::ceil ((pairingCodeExpiresMs - (double) juce::Time::currentTimeMillis()) / 1000.0));
    }

    juce::int64 getPairingExpiryMs() const
    {
        const juce::ScopedLock lock (stateLock);
        ensureCodeCurrentLocked();
        return (juce::int64) pairingCodeExpiresMs;
    }

    juce::String refreshPairingCode()
    {
        const juce::ScopedLock lock (stateLock);
        rotateCodeLocked();
        return pairingCode;
    }

    int getTokenCount() const
    {
        const juce::ScopedLock lock (stateLock);
        return tokens.size();
    }

    void forgetPhones()
    {
        const juce::ScopedLock lock (stateLock);
        tokens.clear();
        tokenClients.clear();
        saveStoreLocked();
    }

    // QR payload placed in the Windows "Connect phone" panel. Contains the
    // short-lived pairing code and expiry, never a stored token.
    juce::String buildQrPayload (const juce::String& host) const
    {
        const juce::ScopedLock lock (stateLock);
        ensureCodeCurrentLocked();

        juce::DynamicObject::Ptr o (new juce::DynamicObject());
        o->setProperty ("v", 1);
        o->setProperty ("proto", 1);
        o->setProperty ("host", host);
        o->setProperty ("port", port);
        o->setProperty ("code", pairingCode);
        o->setProperty ("expires", (juce::int64) pairingCodeExpiresMs);
        o->setProperty ("serverId", serverId);
        o->setProperty ("name", serverName);
        return juce::JSON::toString (juce::var (o.get()), false);
    }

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

    bool sendPerf (int mod, int pitch, int expression)
    {
        return send ("{\"type\":\"perf\",\"mod\":" + juce::String (mod) + ",\"pitch\":" + juce::String (pitch)
                     + ",\"expression\":" + juce::String (expression) + "}");
    }

    bool sendNoteMonitor (bool on, int note, int velocity)
    {
        return send ("{\"type\":\"note\",\"on\":" + juce::String (on ? "true" : "false")
                     + ",\"n\":" + juce::String (note) + ",\"v\":" + juce::String (velocity) + "}");
    }

    bool sendFineFadersToPhone (int mode)
    {
        return send ("{\"type\":\"fineFaders\",\"mode\":" + juce::String (juce::jlimit (0, 5, mode)) + "}");
    }

    bool sendTransposeToPhone (int semitones)
    {
        return send ("{\"type\":\"transpose\",\"semitones\":" + juce::String (semitones) + "}");
    }

    bool sendMetronomeToPhone (bool on, double bpm, const juce::String& style,
                               double clickVolume, double patternVolume, bool patternEnabled)
    {
        juce::DynamicObject::Ptr o (new juce::DynamicObject());
        o->setProperty ("type", "metronome");
        o->setProperty ("on", on);
        o->setProperty ("bpm", bpm);
        o->setProperty ("style", style);
        o->setProperty ("clickVolume", clickVolume);
        o->setProperty ("patternVolume", patternVolume);
        o->setProperty ("patternEnabled", patternEnabled);
        return send (juce::JSON::toString (juce::var (o.get()), true));
    }

private:
    void loadStore()
    {
        const juce::ScopedLock lock (stateLock);
        const auto file = storeFile();
        tokens.clear();
        tokenClients.clear();
        serverId = {};
        serverName = juce::SystemStats::getComputerName();

        if (file.existsAsFile())
        {
            juce::StringArray lines;
            lines.addLines (file.loadFileAsString());

            for (const auto& raw : lines)
            {
                const auto line = raw.trim();

                if (line.startsWith ("serverId "))
                    serverId = line.fromFirstOccurrenceOf ("serverId ", false, false).trim();
                else if (line.startsWith ("token "))
                {
                    const auto rest = line.fromFirstOccurrenceOf ("token ", false, false).trim();
                    const auto t = rest.upToFirstOccurrenceOf (" ", false, false).trim();
                    const auto client = rest.contains (" ") ? rest.fromFirstOccurrenceOf (" ", false, false).trim() : juce::String();

                    if (t.isNotEmpty() && ! tokens.contains (t))
                    {
                        tokens.add (t);
                        if (client.isNotEmpty()) tokenClients[t] = client;
                    }
                }
            }
        }

        if (serverId.isEmpty())
        {
            serverId = randomHex (8);
            saveStoreLocked();
        }
    }

    void saveStoreLocked() const
    {
        const auto file = storeFile();
        file.getParentDirectory().createDirectory();

        juce::StringArray lines;
        lines.add ("serverId " + serverId);

        for (const auto& t : tokens)
        {
            const auto found = tokenClients.find (t);
            lines.add ("token " + t + (found != tokenClients.end() && found->second.isNotEmpty()
                                           ? " " + found->second : juce::String()));
        }

        file.replaceWithText (lines.joinIntoString ("\n") + "\n");
    }

    juce::File storeFile() const
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("Surface")
                   .getChildFile ("android-link.txt");
    }

    static juce::String randomHex (int bytes)
    {
        juce::String out;

        for (int i = 0; i < bytes; ++i)
            out << juce::String::toHexString (juce::Random::getSystemRandom().nextInt (256)).paddedLeft ('0', 2).substring (0, 2);

        return out;
    }

    void rotateCodeLocked()
    {
        pairingCode = juce::String (juce::Random::getSystemRandom().nextInt (900000) + 100000);
        pairingCodeExpiresMs = (double) juce::Time::currentTimeMillis() + (double) pairingLifetimeSeconds * 1000.0;
        PairingCodeChanged();
    }

    void ensureCodeCurrentLocked() const
    {
        if (pairingCode.isEmpty() || (double) juce::Time::currentTimeMillis() >= pairingCodeExpiresMs)
            const_cast<AndroidLink*> (this)->rotateCodeLocked();
    }

    void PairingCodeChanged() {}

    juce::String mintTokenLocked (const juce::String& clientId)
    {
        // one permanent token per phone: re-pairing replaces its previous token
        if (clientId.isNotEmpty())
        {
            for (int i = tokens.size(); --i >= 0;)
            {
                const auto found = tokenClients.find (tokens[i]);

                if (found != tokenClients.end() && found->second == clientId)
                {
                    tokenClients.erase (tokens[i]);
                    tokens.remove (i);
                }
            }
        }

        auto token = randomHex (16);

        while (tokens.contains (token))
            token = randomHex (16);

        tokens.add (token);

        if (clientId.isNotEmpty())
            tokenClients[token] = clientId;

        saveStoreLocked();
        return token;
    }

#if JUCE_WINDOWS
    void openDiscoverySocket()
    {
        closeDiscoverySocket();
        udpSocket = ::socket (AF_INET, SOCK_DGRAM, IPPROTO_UDP);

        if (udpSocket == INVALID_SOCKET)
            return;

        u_long nonBlocking = 1;
        ::ioctlsocket (udpSocket, FIONBIO, &nonBlocking);

        sockaddr_in addr {};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl (INADDR_ANY);
        addr.sin_port = htons ((u_short) discoveryPort);

        if (::bind (udpSocket, reinterpret_cast<sockaddr*> (&addr), sizeof (addr)) == SOCKET_ERROR)
        {
            closeDiscoverySocket();
            return;
        }

        juce::Logger::writeToLog ("[surface] android discovery listening on udp " + juce::String (discoveryPort));
    }

    void closeDiscoverySocket()
    {
        if (udpSocket != INVALID_SOCKET)
        {
            ::closesocket (udpSocket);
            udpSocket = INVALID_SOCKET;
        }
    }

    void pollDiscovery()
    {
        if (udpSocket == INVALID_SOCKET)
            return;

        for (int guard = 0; guard < 4; ++guard)
        {
            char buffer[512];
            sockaddr_in from {};
            int fromLen = (int) sizeof (from);

            const int got = (int) ::recvfrom (udpSocket, buffer, (int) sizeof (buffer) - 1, 0,
                                              reinterpret_cast<sockaddr*> (&from), &fromLen);

            if (got <= 0)
                break;

            buffer[got] = 0;
            const auto text = juce::String::fromUTF8 (buffer, got);

            if (text.contains ("\"discover\""))
            {
                juce::DynamicObject::Ptr reply (new juce::DynamicObject());
                reply->setProperty ("type", "surface");
                reply->setProperty ("protocol", 1);
                reply->setProperty ("name", getServerName());
                reply->setProperty ("port", port);
                reply->setProperty ("serverId", getServerId());
                const auto json = juce::JSON::toString (juce::var (reply.get()), false);

                ::sendto (udpSocket, json.toRawUTF8(), (int) json.getNumBytesAsUTF8(), 0,
                          reinterpret_cast<const sockaddr*> (&from), fromLen);
            }
        }
    }
#endif

    void run() override
    {
        juce::StreamingSocket server;

        if (! server.createListener (port, "0.0.0.0"))
        {
            juce::Logger::writeToLog ("[surface] android link could not listen on "
                                      + juce::String (port));
            return;
        }

       #if JUCE_WINDOWS
        openDiscoverySocket();
       #endif

        {
            const juce::ScopedLock lock (stateLock);
            ensureCodeCurrentLocked();
            juce::Logger::writeToLog ("[surface] android link on " + allAddresses().joinIntoString (" / ")
                                      + " port " + juce::String (port) + " code " + pairingCode);
        }

        std::unique_ptr<juce::StreamingSocket> client;
        double lastTraffic = juce::Time::getMillisecondCounterHiRes();

        while (! threadShouldExit())
        {
           #if JUCE_WINDOWS
            pollDiscovery();
           #endif

            {
                const juce::ScopedLock lock (stateLock);
                ensureCodeCurrentLocked();
            }

            if (client == nullptr)
            {
                if (threadShouldExit())
                    break;

                // bounded wait so stop() is never stuck in accept and discovery
                // stays responsive while no phone is connected
                if (server.waitUntilReady (true, 80) <= 0)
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
                    valuesOverLink.store (false);
                    continue;
                }
            }

            if (juce::Time::getMillisecondCounterHiRes() - lastTraffic > 15000.0)
            {
                juce::Logger::writeToLog ("[surface] android link: heartbeat timeout");
                client.reset();
                lineBytes.clear();
                clientConnected.store (false);
                valuesOverLink.store (false);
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
                valuesOverLink.store (false);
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
        valuesOverLink.store (false);
       #if JUCE_WINDOWS
        closeDiscoverySocket();
       #endif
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

            const auto code = parsed.getProperty ("code", {}).toString().trim();
            const auto sentToken = parsed.getProperty ("token", {}).toString().trim();
            const auto clientId = parsed.getProperty ("clientId", {}).toString().trim();

            juce::String welcomeToken;
            juce::String welcomeServerId, welcomeServerName;
            bool ok = false;
            bool usedToken = false;

            {
                const juce::ScopedLock lock (stateLock);
                ensureCodeCurrentLocked();

                const bool tokenOk = ! sentToken.isEmpty() && tokens.contains (sentToken);
                const bool codeOk = ! code.isEmpty() && code == pairingCode
                                    && (double) juce::Time::currentTimeMillis() < pairingCodeExpiresMs;

                ok = tokenOk || codeOk;
                usedToken = tokenOk;

                if (ok)
                {
                    welcomeToken = tokenOk ? sentToken : mintTokenLocked (clientId);
                    welcomeServerId = serverId;
                    welcomeServerName = serverName;
                }
            }

            if (! ok)
            {
                if (now - failedWindowStart > 60000.0)
                {
                    failedWindowStart = now;
                    failedAttempts = 0;
                }

                if (++failedAttempts >= 5)
                    lockedOutUntil = now + 60000.0;

                const bool staleCode = ! code.isEmpty();
                const auto err = staleCode
                    ? R"({"type":"error","code":"bad_code","message":"Pairing code wrong or expired - scan the new QR in Surface"})"
                    : R"({"type":"error","code":"bad_token","message":"This phone is not paired - scan the QR in Surface"})";
                writeLine (socket, err);
                juce::Logger::writeToLog ("[surface] android link: pairing failed");
                return;
            }

            failedAttempts = 0;

            authenticated = true;
            clientConnected.store (true);
            valuesOverLink.store (parsed.getProperty ("values", {}).toString() == "link");

            juce::DynamicObject::Ptr welcome (new juce::DynamicObject());
            welcome->setProperty ("type", "welcome");
            welcome->setProperty ("protocol", 1);
            welcome->setProperty ("server", "Surface");
            welcome->setProperty ("serverName", welcomeServerName);
            welcome->setProperty ("serverId", welcomeServerId);
            welcome->setProperty ("rig", juce::String());
            welcome->setProperty ("fineFaders", sink.getFineFaders ? juce::jlimit (0, 5, sink.getFineFaders()) : 0);
            welcome->setProperty ("transpose", sink.getTranspose ? sink.getTranspose() : 0);
            welcome->setProperty ("metronomeOn", sink.getMetronomeOn ? sink.getMetronomeOn() : false);
            welcome->setProperty ("metronomeBpm", sink.getMetronomeBpm ? sink.getMetronomeBpm() : 120.0);
            welcome->setProperty ("metronomeStyle", sink.getMetronomeStyle ? sink.getMetronomeStyle() : juce::String());
            juce::Array<juce::var> styleList;
            if (sink.getMetronomeStyles)
                for (const auto& styleName : sink.getMetronomeStyles())
                    styleList.add (styleName);
            welcome->setProperty ("metronomeStyles", styleList);
            welcome->setProperty ("clickVolume", sink.getClickVolume ? sink.getClickVolume() : 0.9);
            welcome->setProperty ("patternVolume", sink.getPatternVolume ? sink.getPatternVolume() : 0.7);
            welcome->setProperty ("patternEnabled", sink.isPatternEnabled ? sink.isPatternEnabled() : true);
            welcome->setProperty ("token", welcomeToken);
            welcome->setProperty ("revision", (int) revision.load());

            writeLine (socket, juce::JSON::toString (juce::var (welcome.get()), true));

            if (sink.buildLayout)
                writeLine (socket, sink.buildLayout());

            if (sink.buildRhythmState)
            {
                const auto stateLine = sink.buildRhythmState();

                if (stateLine.isNotEmpty())
                    writeLine (socket, stateLine);
            }

            if (sink.buildRhythmLibrary)
            {
                const auto libraryLine = sink.buildRhythmLibrary();

                if (libraryLine.isNotEmpty())
                    writeLine (socket, libraryLine);
            }

            juce::Logger::writeToLog (juce::String ("[surface] android link: phone paired")
                                      + (usedToken ? " (token)" : " (code)"));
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

        if (type == "mod" && sink.onMod)
        {
            if (! authenticated)
                return;

            sink.onMod (juce::jlimit (1, 16, (int) parsed.getProperty ("ch", 1)),
                        juce::jlimit (0, 127, (int) parsed.getProperty ("v", 0)));
            return;
        }

        if (type == "pitch" && sink.onPitch)
        {
            if (! authenticated)
                return;

            sink.onPitch (juce::jlimit (1, 16, (int) parsed.getProperty ("ch", 1)),
                          juce::jlimit (0, 16383, (int) parsed.getProperty ("v", 8192)));
            return;
        }

        if (type == "expression" && sink.onExpression)
        {
            if (! authenticated)
                return;

            sink.onExpression (juce::jlimit (1, 16, (int) parsed.getProperty ("ch", 1)),
                               juce::jlimit (0, 127, (int) parsed.getProperty ("v", 0)));
            return;
        }

        if (type == "noteOn" && sink.onNoteOn)
        {
            if (! authenticated)
                return;

            sink.onNoteOn (juce::jlimit (1, 16, (int) parsed.getProperty ("ch", 1)),
                           juce::jlimit (0, 127, (int) parsed.getProperty ("n", 60)),
                           juce::jlimit (0, 127, (int) parsed.getProperty ("v", 100)));
            return;
        }

        if (type == "noteOff" && sink.onNoteOff)
        {
            if (! authenticated)
                return;

            sink.onNoteOff (juce::jlimit (1, 16, (int) parsed.getProperty ("ch", 1)),
                            juce::jlimit (0, 127, (int) parsed.getProperty ("n", 60)));
            return;
        }

        if (type == "metronome")
        {
            if (! authenticated)
                return;

            const bool hasOn = parsed.hasProperty ("on");
            const bool hasBpm = parsed.hasProperty ("bpm");

            if ((hasOn || hasBpm) && sink.onMetronome)
                sink.onMetronome ((bool) parsed.getProperty ("on", false),
                                  (double) parsed.getProperty ("bpm", 120.0));

            if (sink.onMetronomeSettings
                && (parsed.hasProperty ("style") || parsed.hasProperty ("clickVolume")
                    || parsed.hasProperty ("patternVolume") || parsed.hasProperty ("patternEnabled")))
            {
                sink.onMetronomeSettings (
                    parsed.getProperty ("style", {}).toString(),
                    juce::jlimit (0.0, 1.5, (double) parsed.getProperty ("clickVolume", 0.9)),
                    juce::jlimit (0.0, 1.5, (double) parsed.getProperty ("patternVolume", 0.7)),
                    (bool) parsed.getProperty ("patternEnabled", true));
            }
            return;
        }

        if (type == "unpair")
        {
            if (! authenticated)
                return;

            const auto sentToken = parsed.getProperty ("token", {}).toString().trim();
            const auto clientId = parsed.getProperty ("clientId", {}).toString().trim();

            {
                const juce::ScopedLock lock (stateLock);

                for (int i = tokens.size(); --i >= 0;)
                {
                    const auto t = tokens[i];
                    const auto found = tokenClients.find (t);
                    const bool byToken = ! sentToken.isEmpty() && t == sentToken;
                    const bool byClient = ! clientId.isEmpty()
                                          && found != tokenClients.end()
                                          && found->second == clientId;

                    if (byToken || byClient)
                    {
                        tokens.remove (i);
                        tokenClients.erase (t);
                    }
                }

                saveStoreLocked();
            }
            return;
        }

        if (type == "rhythm")
        {
            if (! authenticated)
                return;

            if (sink.onRhythm)
                sink.onRhythm (line);
            return;
        }

        if (type == "fineFaders" && sink.onFineFaders)
        {
            if (! authenticated)
                return;

            sink.onFineFaders (juce::jlimit (0, 5, (int) parsed.getProperty ("mode", 0)));
            return;
        }

        if (type == "transpose" && sink.onTranspose)
        {
            if (! authenticated)
                return;

            sink.onTranspose (juce::jlimit (-24, 24, (int) parsed.getProperty ("semitones", 0)));
            return;
        }
    }

    int indexOfNewline() const
    {
        for (int i = 0; i < (int) lineBytes.size(); ++i)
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
    std::atomic<bool> valuesOverLink { false };
    std::atomic<int> revision { 1 };

    mutable juce::CriticalSection stateLock;
    mutable juce::String pairingCode;
    mutable double pairingCodeExpiresMs = 0.0;
    bool storeLoaded = false;
    juce::String serverId, serverName;
    juce::StringArray tokens;
    std::map<juce::String, juce::String> tokenClients;

    juce::CriticalSection queueLock;
    juce::StringArray pending;
    std::vector<char> lineBytes;
    bool authenticated = false;
    int zeroReads = 0;
    int failedAttempts = 0;
    double failedWindowStart = 0.0;
    double lockedOutUntil = 0.0;
    double connectTime = 0.0;

   #if JUCE_WINDOWS
    SOCKET udpSocket = INVALID_SOCKET;
   #endif
};

} // namespace surface

