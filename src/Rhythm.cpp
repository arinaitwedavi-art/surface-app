#include "Rhythm.h"
#include "RhythmInstrumentTable.h"

#include <BinaryData.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace surface
{

int rhythmPartForChannel (int midiChannel) noexcept
{
    switch (midiChannel)
    {
        case 10: return partDrums;
        case 9:  return partPercussion;
        case 11: return partBass;
        case 12: return partChords;
        case 13: return partChords;
        case 14: return partPad;
        case 15: return partPhrase1;
        case 16: return partPhrase2;
        default: return -1;
    }
}

const char* rhythmPartName (int part) noexcept
{
    static const char* names[] { "Drums", "Percussion", "Bass", "Chords", "Pad", "Phrase 1", "Phrase 2" };
    return juce::isPositiveAndBelow (part, numRhythmParts) ? names[part] : "";
}

int RhythmStyleData::findSection (RhythmSectionRole role, int letter) const noexcept
{
    for (int i = 0; i < (int) sections.size(); ++i)
    {
        const auto& s = sections[(size_t) i];
        if (s.role == role && (letter < 0 || s.letter == letter))
            return i;
    }

    return -1;
}

int RhythmStyleData::findFirstFill (int mainLetter) const noexcept
{
    int fallback = -1;

    for (int i = 0; i < (int) sections.size(); ++i)
    {
        const auto& s = sections[(size_t) i];
        if (s.role != RhythmSectionRole::fill)
            continue;

        if (fallback < 0)
            fallback = i;

        if (s.letter == mainLetter)
            return i;
    }

    return fallback;
}

bool RhythmStyleData::hasPart (int part) const noexcept
{
    for (const auto& s : sections)
        for (const auto& n : s.notes)
            if (n.part == part)
                return true;

    return false;
}

namespace
{

enum RhythmAccSlot
{
    accSubRhythm = 0,
    accRhythm,
    accBass,
    accChord1,
    accChord2,
    accPad,
    accPhrase1,
    accPhrase2,
    numRhythmAccSlots
};

int defaultGmForAccType (int accType) noexcept
{
    switch (accType)
    {
        case accBass:    return 35;
        case accChord1:  return 26;
        case accChord2:  return 0;
        case accPad:     return 50;
        case accPhrase1: return 62;
        case accPhrase2: return 2;
        default:         return 0;
    }
}

int resolveGmProgram (int bankMSB, int bankLSB, int program, int accType) noexcept
{
    if (accType == accSubRhythm || accType == accRhythm)
        return -1;

    if (program < 0)
        return defaultGmForAccType (accType);

    const int msb = bankMSB >= 0 ? bankMSB : 0;
    const int lsb = bankLSB >= 0 ? bankLSB : 0;
    const uint16_t key = (uint16_t) (msb * 128 + lsb);

    for (int i = 0; i < numRhythmInstrumentPatches; ++i)
    {
        const auto& p = rhythmInstrumentPatches[i];

        if (p.bankKey == key && (int) p.program == program)
            return (int) p.gmProgram;
    }

    // Mirrors YamahaInstrumentFinder: GM-compatible banks use the raw
    // program change, otherwise use the AccType default GM1 instrument.
    if (msb == 0 || msb == 104 || msb == 109)
        return juce::jlimit (0, 127, program);

    return defaultGmForAccType (accType);
}

float channelVolumeGain (int value) noexcept
{
    const float v = (float) juce::jlimit (0, 127, value) / 127.0f;
    return v * v; // FluidSynth / General MIDI CC7 volume curve
}

float velocityGain (int velocity) noexcept
{
    const float v = (float) juce::jlimit (0, 127, velocity) / 127.0f;
    return v * v; // matches FluidSynth's percussive velocity response
}

void panGains (float pan, float& left, float& right) noexcept
{
    const float p = juce::jlimit (-1.0f, 1.0f, pan);
    const float angle = (p + 1.0f) * 0.25f * juce::MathConstants<float>::pi;
    // Equal-power law: centre is -3 dB per channel, hard-pan is unity on one side.
    left = std::cos (angle);
    right = std::sin (angle);
}

float baseGainForPart (int part) noexcept
{
    // CC7 volume and note velocity are applied with the same squared curves
    // FluidSynth uses. These makeup gains put a typical style at a healthy
    // level before the rhythm bus soft limiter (max +1.0).
    switch (part)
    {
        case partDrums:      return 4.20f;
        case partPercussion: return 3.60f;
        case partBass:       return 4.20f;
        case partChords:     return 3.40f;
        case partPad:        return 3.00f;
        case partPhrase1:    return 3.60f;
        case partPhrase2:    return 3.60f;
        default:             return 3.50f;
    }
}

struct RawNote
{
    int64_t start = 0;
    int64_t duration = 1;
    int channel = 1;
    int note = 60;
    int velocity = 100;
};

struct Marker
{
    int64_t tick = 0;
    juce::String text;
};

struct SectionMarker
{
    int64_t tick = 0;
    juce::String name;
    RhythmSectionRole role = RhythmSectionRole::main;
    int letter = 0;
};

bool readVlq (const uint8_t* data, size_t size, size_t& pos, uint32_t& value) noexcept
{
    value = 0;

    for (int i = 0; i < 4; ++i)
    {
        if (pos >= size)
            return false;

        const uint8_t b = data[pos++];
        value = (value << 7) | (uint32_t) (b & 0x7f);

        if ((b & 0x80) == 0)
            return true;
    }

    return false;
}

juce::String normalisedSectionKey (const juce::String& text)
{
    const auto trimmed = text.trim().toLowerCase();
    juce::String out;
    bool lastSpace = true;

    for (int i = 0; i < trimmed.length(); ++i)
    {
        const auto ch = trimmed[i];

        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n')
        {
            if (! lastSpace)
                out << ' ';

            lastSpace = true;
        }
        else
        {
            out << ch;
            lastSpace = false;
        }
    }

    return out.trimEnd();
}

bool parseSectionMarker (const Marker& marker, SectionMarker& out)
{
    const auto text = marker.text.trim();
    out.tick = marker.tick;
    out.name = text;

    auto parseLetter = [&text] (int offset) -> int
    {
        if (offset < 0 || offset >= text.length())
            return -1;

        const auto ch = juce::CharacterFunctions::toUpperCase (text[offset]);
        if (ch >= 'A' && ch <= 'D')
            return (int) (ch - 'A');

        return -1;
    };

    if (text.startsWithIgnoreCase ("Main "))
    {
        const int letter = parseLetter (5);
        if (letter < 0) return false;
        out.role = RhythmSectionRole::main;
        out.letter = letter;
        return true;
    }

    if (text.startsWithIgnoreCase ("Intro "))
    {
        const int letter = parseLetter (6);
        out.role = RhythmSectionRole::intro;
        out.letter = letter >= 0 ? letter : 0;
        return true;
    }

    if (text.startsWithIgnoreCase ("Ending "))
    {
        const int letter = parseLetter (7);
        out.role = RhythmSectionRole::ending;
        out.letter = letter >= 0 ? letter : 0;
        return true;
    }

    if (text.startsWithIgnoreCase ("Fill In "))
    {
        const int offset = 8;
        int letter = parseLetter (offset);
        if (letter < 0 && text.length() > offset + 1)
            letter = parseLetter (offset + 1);

        out.role = RhythmSectionRole::fill;
        out.letter = letter >= 0 ? letter : 0;
        return true;
    }

    if (text.startsWithIgnoreCase ("Fill "))
    {
        const int letter = parseLetter (5);
        out.role = RhythmSectionRole::fill;
        out.letter = letter >= 0 ? letter : 0;
        return true;
    }

    return false;
}

bool parsePrs (const juce::MemoryBlock& fileBytes, RhythmStyleData& style, juce::String& error)
{
    const auto* data = static_cast<const uint8_t*> (fileBytes.getData());
    const size_t size = fileBytes.getSize();
    const bool trace = juce::SystemStats::getEnvironmentVariable ("SURFACE_RHYTHM_TRACE", {}) == "1";
    auto traceLog = [trace] (const juce::String& message)
    {
        if (trace)
            juce::Logger::writeToLog ("[surface] rhythm trace: " + message);
    };
    traceLog ("parse start");

    if (data == nullptr || size < 14 || std::memcmp (data, "MThd", 4) != 0)
    {
        error = "Not a Standard MIDI / Yamaha style file";
        return false;
    }

    auto readBe16 = [data] (size_t p) -> uint16_t
    {
        return (uint16_t) ((uint16_t) data[p] << 8 | (uint16_t) data[p + 1]);
    };

    auto readBe32 = [data] (size_t p) -> uint32_t
    {
        return (uint32_t) data[p] << 24 | (uint32_t) data[p + 1] << 16
               | (uint32_t) data[p + 2] << 8 | (uint32_t) data[p + 3];
    };

    const uint32_t headerLength = readBe32 (4);
    if (headerLength < 6 || 8 + headerLength > size)
    {
        error = "Invalid MIDI header";
        return false;
    }

    const int format = (int) readBe16 (8);
    const int trackCount = (int) readBe16 (10);
    const int division = (int) readBe16 (12);

    if (division <= 0 || format > 1 || trackCount <= 0)
    {
        error = "Unsupported MIDI timing format";
        return false;
    }

    style.ppq = division;

    std::vector<RawNote> rawNotes;
    std::vector<Marker> markers;
    int64_t maxTick = 0;
    bool haveTimeSig = false;

    size_t chunkPos = 8 + (size_t) headerLength;

    // SInt section: per-source-channel instrument/volume/pan settings.
    std::array<int, 17> sintBankMSB, sintBankLSB, sintProgram, sintVolume, sintPan;
    std::array<bool, 17> sintMega {};
    sintBankMSB.fill (-1);
    sintBankLSB.fill (-1);
    sintProgram.fill (-1);
    sintVolume.fill (100);
    sintPan.fill (64);
    int curBankMSB = -1;
    int curBankLSB = -1;
    bool insideSInt = false;

    for (int track = 0; track < trackCount && chunkPos + 8 <= size; ++track)
    {
        while (chunkPos + 8 <= size && std::memcmp (data + chunkPos, "MTrk", 4) != 0)
            chunkPos += 8 + readBe32 (chunkPos + 4);

        if (chunkPos + 8 > size || std::memcmp (data + chunkPos, "MTrk", 4) != 0)
            break;

        const size_t trackLength = readBe32 (chunkPos + 4);
        size_t pos = chunkPos + 8;
        const size_t trackEnd = std::min (size, pos + trackLength);
        chunkPos = trackEnd;

        int64_t tick = 0;
        uint8_t runningStatus = 0;
        std::map<int, std::pair<int64_t, int>> activeNotes;

        while (pos < trackEnd)
        {
            uint32_t delta = 0;
            if (! readVlq (data, trackEnd, pos, delta))
                break;
            tick += (int64_t) delta;

            if (pos >= trackEnd)
                break;

            uint8_t status = data[pos];
            if (status & 0x80)
                ++pos;
            else if (runningStatus != 0)
                status = runningStatus;
            else
                break;

            if (status == 0xff)
            {
                if (pos >= trackEnd)
                    break;

                const uint8_t metaType = data[pos++];
                uint32_t len = 0;
                if (! readVlq (data, trackEnd, pos, len) || pos + len > trackEnd)
                    break;

                if (metaType == 0x2f)
                {
                    maxTick = std::max (maxTick, tick);
                    break;
                }

                if (metaType == 0x06)
                {
                    juce::String text = juce::String::fromUTF8 (
                        reinterpret_cast<const char*> (data + pos), (int) len);
                    text = text.trim();
                    if (text.isNotEmpty())
                    {
                        markers.push_back ({ tick, text });

                        if (text.equalsIgnoreCase ("SInt"))
                            insideSInt = true;
                        else if (insideSInt)
                            insideSInt = false;
                    }
                }
                else if (metaType == 0x58 && len >= 2 && ! haveTimeSig)
                {
                    const int num = juce::jlimit (1, 16, (int) data[pos]);
                    const int denPow = juce::jlimit (0, 6, (int) data[pos + 1]);
                    style.timeSigNum = num;
                    style.timeSigDen = 1 << denPow;
                    haveTimeSig = true;
                }

                pos += len;
                runningStatus = 0;
                continue;
            }

            if (status == 0xf0 || status == 0xf7)
            {
                uint32_t len = 0;
                if (! readVlq (data, trackEnd, pos, len) || pos + len > trackEnd)
                    break;
                pos += len;
                runningStatus = 0;
                continue;
            }

            const int type = status & 0xf0;
            const int channel = (status & 0x0f) + 1;
            runningStatus = status;

            if (type == 0xc0 || type == 0xd0)
            {
                if (pos + 1 > trackEnd) break;
                const int pc = data[pos++];

                if (insideSInt && type == 0xc0 && channel >= 1 && channel <= 16
                    && sintProgram[(size_t) channel] < 0)
                {
                    sintBankMSB[(size_t) channel] = curBankMSB;
                    sintBankLSB[(size_t) channel] = curBankLSB;
                    sintProgram[(size_t) channel] = juce::jlimit (0, 127, pc);

                    if (curBankMSB == 8) // Tyros MegaVoice bank
                        sintMega[(size_t) channel] = true;
                }

                continue;
            }

            if (pos + 2 > trackEnd)
                break;

            const int d1 = data[pos];
            const int d2 = data[pos + 1];
            pos += 2;

            if (type == 0xb0)
            {
                if (insideSInt)
                {
                    if (d1 == 0)
                        curBankMSB = d2;
                    else if (d1 == 32)
                        curBankLSB = d2;

                    if (channel >= 1 && channel <= 16)
                    {
                        if (d1 == 7)
                            sintVolume[(size_t) channel] = juce::jlimit (0, 127, d2);
                        else if (d1 == 10)
                            sintPan[(size_t) channel] = juce::jlimit (0, 127, d2);
                    }
                }

                continue;
            }

            const int key = (channel << 7) | juce::jlimit (0, 127, d1);

            if (type == 0x90 && d2 > 0)
            {
                // JJazzLab ignores high notes of MegaVoice channels (above C6):
                // they are articulation/noise data in Tyros MegaVoice styles.
                if (! (channel >= 1 && channel <= 16 && sintMega[(size_t) channel] && d1 >= 84))
                    activeNotes[key] = { tick, juce::jlimit (1, 127, d2) };
            }
            else if (type == 0x80 || (type == 0x90 && d2 == 0))
            {
                const auto found = activeNotes.find (key);
                if (found != activeNotes.end())
                {
                    RawNote n;
                    n.start = found->second.first;
                    n.duration = std::max<int64_t> (1, tick - n.start);
                    n.channel = channel;
                    n.note = juce::jlimit (0, 127, d1);
                    n.velocity = found->second.second;
                    rawNotes.push_back (n);
                    activeNotes.erase (found);
                }
            }
        }

        for (const auto& item : activeNotes)
        {
            RawNote n;
            n.start = item.second.first;
            n.duration = 1;
            n.channel = item.first >> 7;
            n.note = item.first & 127;
            n.velocity = item.second.second;
            rawNotes.push_back (n);
        }

        maxTick = std::max (maxTick, tick);
    }

    traceLog ("midi tracks parsed: notes=" + juce::String ((int) rawNotes.size())
              + " markers=" + juce::String ((int) markers.size()));

    // Yamaha SFF extension chunks follow the MIDI tracks. CASM tells which
    // source MIDI channel is used for each accompaniment part (Drums,
    // Percussion, Bass, Chords, Pad, Phrase 1/2) in each style section. Source
    // channels are not always the canonical 9..16, so using this mapping is
    // what makes part presets and mutes follow the actual style parts.
    struct ChannelAssignment
    {
        std::array<int, 17> part;
        std::array<int, 17> acc;
    };
    std::map<juce::String, ChannelAssignment> channelMaps;
    {

        size_t extPos = chunkPos;

        while (extPos + 8 <= size)
        {
            const uint32_t extLen = readBe32 (extPos + 4);
            const size_t bodyStart = extPos + 8;
            traceLog ("ext chunk at " + juce::String ((int) extPos) + " len " + juce::String ((int) extLen));

            if (bodyStart + extLen > size)
                break;

            if (std::memcmp (data + extPos, "CASM", 4) == 0)
            {
                const size_t bodyEnd = bodyStart + extLen;
                size_t p = bodyStart;

                while (p + 8 <= bodyEnd && std::memcmp (data + p, "CSEG", 4) == 0)
                {
                    const uint32_t segLen = readBe32 (p + 4);
                    size_t q = p + 8;
                    const size_t segEnd = std::min (bodyEnd, q + (size_t) segLen);
                    p = segEnd;
                    traceLog ("cseg at " + juce::String ((int) q) + " len " + juce::String ((int) segLen));

                    if (q + 8 > segEnd || std::memcmp (data + q, "Sdec", 4) != 0)
                        continue;

                    const uint32_t sdecLen = readBe32 (q + 4);
                    q += 8;
                    traceLog ("sdec len " + juce::String ((int) sdecLen));

                    if (q + sdecLen > segEnd)
                        continue;

                    const auto sdec = juce::String::fromUTF8 (
                        reinterpret_cast<const char*> (data + q), (int) sdecLen);
                    q += sdecLen;
                    traceLog ("sdec text " + sdec);

                    static const int destParts[8] {
                        partPercussion, partDrums, partBass, partChords,
                        partChords, partPad, partPhrase1, partPhrase2
                    };

                    ChannelAssignment partMap;
                    partMap.part.fill (-1);
                    partMap.acc.fill (-1);
                    bool anyPart = false;

                    while (q + 8 <= segEnd)
                    {
                        const bool isCtab = std::memcmp (data + q, "Ctab", 4) == 0;
                        const bool isCtb2 = std::memcmp (data + q, "Ctb2", 4) == 0;
                        const uint32_t partLen = readBe32 (q + 4);
                        traceLog ("part " + juce::String ((int) q) + " len " + juce::String ((int) partLen));
                        q += 8;

                        if (q + partLen > segEnd)
                            break;

                        if ((isCtab || isCtb2) && partLen >= 10)
                        {
                            const int srcChannel = (int) data[q] + 1;
                            const int destChannel = (int) data[q + 9];

                            if (srcChannel >= 1 && srcChannel <= 16
                                && destChannel >= 8 && destChannel <= 15)
                            {
                                const int slot = destChannel - 8;
                                partMap.acc[(size_t) srcChannel] = slot;
                                partMap.part[(size_t) srcChannel] = destParts[slot];
                                anyPart = true;
                            }
                        }

                        q += partLen;
                    }

                    if (anyPart)
                    {
                        traceLog ("anyPart true, splitting sdec");
                        const auto names = juce::StringArray::fromTokens (sdec, ",", "");
                        traceLog ("tokens " + juce::String (names.size()));

                        for (int ni = 0; ni < names.size(); ++ni)
                        {
                            const auto key = normalisedSectionKey (names[ni]);
                            traceLog ("token key " + key);

                            if (key.isNotEmpty())
                                channelMaps[key] = partMap;
                        }

                        traceLog ("cseg done");
                    }
                }
            }

            extPos = bodyStart + extLen;
        }
    }

    traceLog ("casm parsed: sections=" + juce::String ((int) channelMaps.size()));

    if (markers.empty())
    {
        error = "No style sections found";
        return false;
    }

    style.barTicks = juce::jmax (1, style.ppq * 4 * style.timeSigNum / juce::jmax (1, style.timeSigDen));

    std::sort (markers.begin(), markers.end(),
               [] (const Marker& a, const Marker& b) { return a.tick < b.tick; });

    std::vector<SectionMarker> sections;
    for (const auto& m : markers)
    {
        SectionMarker sm;
        if (parseSectionMarker (m, sm))
        {
            if (! sections.empty() && sections.back().tick == sm.tick)
                continue;
            sections.push_back (sm);
        }
    }

    if (sections.empty())
    {
        error = "No Main/Intro/Fill/Ending markers found";
        return false;
    }

    traceLog ("sections found: " + juce::String ((int) sections.size()));
    std::sort (rawNotes.begin(), rawNotes.end(),
               [] (const RawNote& a, const RawNote& b) { return a.start < b.start; });

    traceLog ("notes sorted: " + juce::String ((int) rawNotes.size()));

    for (size_t i = 0; i < sections.size(); ++i)
    {
        traceLog ("section " + juce::String ((int) i) + " " + sections[i].name);
        const int64_t start = sections[i].tick;
        const int64_t end = (i + 1 < sections.size()) ? sections[i + 1].tick : maxTick;

        if (end <= start)
            continue;

        RhythmSection sec;
        sec.name = sections[i].name;
        sec.role = sections[i].role;
        sec.letter = sections[i].letter;
        sec.lengthTicks = (int) juce::jlimit<int64_t> (1, std::numeric_limits<int>::max() / 4, end - start);

        const auto mapIt = channelMaps.find (normalisedSectionKey (sections[i].name));
        const ChannelAssignment* partMap = mapIt != channelMaps.end() ? &mapIt->second : nullptr;

        auto it = std::lower_bound (rawNotes.begin(), rawNotes.end(), start,
                                    [] (const RawNote& n, int64_t value) { return n.start < value; });

        for (; it != rawNotes.end() && it->start < end; ++it)
        {
            const int srcChannel = juce::jlimit (1, 16, it->channel);
            int part = -1;
            int accType = -1;

            if (partMap != nullptr)
            {
                part = partMap->part[(size_t) srcChannel];
                accType = partMap->acc[(size_t) srcChannel];
            }

            if (part < 0)
            {
                part = rhythmPartForChannel (srcChannel);

                if (part >= 0)
                {
                    switch (part)
                    {
                        case partDrums:      accType = accRhythm; break;
                        case partPercussion: accType = accSubRhythm; break;
                        case partBass:       accType = accBass; break;
                        case partChords:     accType = accChord2; break;
                        case partPad:        accType = accPad; break;
                        case partPhrase1:    accType = accPhrase1; break;
                        case partPhrase2:    accType = accPhrase2; break;
                        default:             break;
                    }
                }
            }


            if (part < 0 || accType < 0)
                continue;

            // Ignore data bytes beyond the playable sample range on melodic
            // parts; SFF chord/phrase tracks occasionally carry them as
            // articulation or sound-effect markers.
            if (part != partDrums && part != partPercussion
                && (it->note < 12 || it->note > 108))
                continue;

            RhythmNote rn;
            rn.tick = (int) (it->start - start);
            rn.duration = (int) juce::jlimit<int64_t> (1, sec.lengthTicks - rn.tick, it->duration);
            rn.channel = srcChannel;
            rn.note = it->note;
            rn.velocity = it->velocity;
            rn.part = part;
            rn.accType = accType;

            const int pc = sintProgram[(size_t) srcChannel];

            if (pc >= 0)
            {
                rn.program = resolveGmProgram (sintBankMSB[(size_t) srcChannel],
                                               sintBankLSB[(size_t) srcChannel],
                                               pc, accType);
                rn.volume = channelVolumeGain (sintVolume[(size_t) srcChannel]);
            }
            else
            {
                rn.program = resolveGmProgram (-1, -1, -1, accType);
                rn.volume = 1.0f;
            }

            rn.pan = juce::jlimit (-1.0f, 1.0f,
                                   ((float) juce::jlimit (0, 127, sintPan[(size_t) srcChannel]) - 64.0f) / 63.0f);
            sec.notes.push_back (rn);
        }

        std::stable_sort (sec.notes.begin(), sec.notes.end(),
                          [] (const RhythmNote& a, const RhythmNote& b)
                          {
                              if (a.tick != b.tick) return a.tick < b.tick;
                              if (a.part != b.part) return a.part < b.part;
                              return a.note < b.note;
                          });

        style.sections.push_back (std::move (sec));
    }

    if (style.sections.empty())
    {
        error = "Style has no usable sections";
        return false;
    }

    return true;
}

template <typename T>
T readLe (const uint8_t* p) noexcept
{
    T value {};
    std::memcpy (&value, p, sizeof (T));
    return value;
}

} // namespace

bool RhythmStyleLoader::load (const juce::File& file, std::shared_ptr<RhythmStyleData>& out,
                              juce::String& error)
{
    if (file == juce::File() || ! file.existsAsFile())
    {
        error = "Style file not found";
        return false;
    }

    juce::MemoryBlock bytes;
    if (! file.loadFileAsData (bytes))
    {
        error = "Could not read style file";
        return false;
    }

    auto style = std::make_shared<RhythmStyleData>();
    style->name = file.getFileNameWithoutExtension();
    style->path = file.getFullPathName();

    if (juce::SystemStats::getEnvironmentVariable ("SURFACE_RHYTHM_TRACE", {}) == "1")
        juce::Logger::writeToLog ("[surface] rhythm trace load: " + file.getFullPathName());

    if (! parsePrs (bytes, *style, error))
        return false;

    out = std::move (style);
    return true;
}

//==============================================================================
struct RhythmPlayer::Kit
{
    struct Pitched
    {
        int root = 60;
        std::vector<int16_t> pcm;
    };

    double sourceRate = 44100.0;
    std::map<int, std::vector<Pitched>> pitched;
    std::map<int, std::vector<int16_t>> drums;
    std::map<int, float> drumLevel;   // per-drum gain so the kit sits evenly
    bool loaded = false;

    bool load()
    {
        int dataSize = 0;
        const auto* raw = reinterpret_cast<const uint8_t*> (
            BinaryData::getNamedResource ("rhythm_kit_bin", dataSize));

        if (raw == nullptr || dataSize < 20 || std::memcmp (raw, "SRHK", 4) != 0)
            return false;

        size_t pos = 4;
        const auto* end = raw + dataSize;

        auto need = [&] (size_t n) { return pos + n <= (size_t) (end - raw); };
        auto u16 = [&] () { const auto v = readLe<uint16_t> (raw + pos); pos += 2; return v; };
        auto u32 = [&] () { const auto v = readLe<uint32_t> (raw + pos); pos += 4; return v; };

        const uint32_t version = u32();
        if (version != 1)
            return false;

        sourceRate = (double) u32();
        const uint32_t drumCount = u32();
        if (sourceRate < 8000.0 || drumCount > 256)
            return false;

        for (uint32_t i = 0; i < drumCount; ++i)
        {
            if (! need (8)) return false;
            const int note = (int) u16();
            (void) u16();
            const uint32_t frames = u32();
            if (! need ((size_t) frames * 2u))
                return false;

            std::vector<int16_t> pcm;
            pcm.resize (frames);
            for (uint32_t j = 0; j < frames; ++j)
            {
                pcm[(size_t) j] = readLe<int16_t> (raw + pos);
                pos += 2;
            }
            if (! pcm.empty())
                drums[note] = std::move (pcm);
        }

        if (! need (4)) return false;
        const uint32_t bankCount = u32();
        if (bankCount > 128)
            return false;

        for (uint32_t b = 0; b < bankCount; ++b)
        {
            if (! need (8)) return false;
            const int program = (int) u16();
            (void) u16();
            const uint32_t roots = u32();
            if (roots > 16) return false;
            auto& bank = pitched[program];

            for (uint32_t r = 0; r < roots; ++r)
            {
                if (! need (8)) return false;
                const int root = (int) u16();
                (void) u16();
                const uint32_t frames = u32();
                if (! need ((size_t) frames * 2u))
                    return false;

                Pitched p;
                p.root = root;
                p.pcm.resize (frames);
                for (uint32_t j = 0; j < frames; ++j)
                {
                    p.pcm[(size_t) j] = readLe<int16_t> (raw + pos);
                    pos += 2;
                }
                if (! p.pcm.empty())
                    bank.push_back (std::move (p));
            }
        }

        // Even out the kit: scale each drum toward the median peak of the kit.
        std::vector<int> peaks;
        std::map<int, int> peakOf;

        for (const auto& d : drums)
        {
            int peak = 0;
            for (auto s : d.second)
                peak = std::max (peak, std::abs ((int) s));

            peakOf[d.first] = peak;
            if (peak > 0)
                peaks.push_back (peak);
        }

        if (! peaks.empty())
        {
            std::sort (peaks.begin(), peaks.end());
            const float median = (float) peaks[peaks.size() / 2];

            for (const auto& pk : peakOf)
            {
                const float ratio = pk.second > 0 ? median / (float) pk.second : 1.0f;
                drumLevel[pk.first] = juce::jlimit (0.5f, 2.0f, ratio);
            }
        }

        loaded = ! drums.empty() && ! pitched.empty();
        return loaded;
    }

    float drumGainFor (int note) const
    {
        const auto it = drumLevel.find (note);
        return it != drumLevel.end() ? it->second : 1.0f;
    }

    const std::vector<int16_t>* drumFor (int note) const
    {
        // The kit contains every note the JJazzLab drum bank actually renders.
        // A note missing from it is silent in the SoundFont itself (for example
        // the unused 86..96 slots), so do not substitute a different drum.
        const auto it = drums.find (note);
        return it != drums.end() ? &it->second : nullptr;
    }

    const Pitched* pitchedFor (int program, int fallbackProgram, int note) const
    {
        auto findInBank = [this, note] (int bankProgram) -> const Pitched*
        {
            const auto bankIt = pitched.find (bankProgram);
            if (bankIt == pitched.end() || bankIt->second.empty())
                return nullptr;

            const Pitched* best = nullptr;
            int bestDist = 1000;

            for (const auto& p : bankIt->second)
            {
                const int d = std::abs (p.root - note);
                if (d < bestDist)
                {
                    bestDist = d;
                    best = &p;
                }
            }

            return best;
        };

        if (const auto* p = findInBank (program))
            return p;

        if (fallbackProgram != program)
            if (const auto* p = findInBank (fallbackProgram))
                return p;

        // Nearest available program number (same instrument family first).
        int bestProgram = -1;
        int bestDist = 1000;

        for (const auto& entry : pitched)
        {
            if (entry.second.empty())
                continue;

            const int d = std::abs (entry.first - program);
            if (d < bestDist)
            {
                bestDist = d;
                bestProgram = entry.first;
            }
        }

        return bestProgram >= 0 ? findInBank (bestProgram) : nullptr;
    }
};

RhythmPlayer::RhythmPlayer()
{
    kit = std::make_unique<Kit>();
    const bool loaded = kit->load();

    int pitchedRootCount = 0;
    for (const auto& bank : kit->pitched)
        pitchedRootCount += (int) bank.second.size();

    juce::Logger::writeToLog (juce::String ("[surface] rhythm kit ")
                              + (loaded ? "loaded" : "FAILED")
                              + ": drums=" + juce::String ((int) kit->drums.size())
                              + " instruments=" + juce::String ((int) kit->pitched.size())
                              + " pitchedRoots=" + juce::String (pitchedRootCount));

    for (auto& g : partGains)
        g.store (1.0f, std::memory_order_relaxed);

    for (auto& e : partEnabled)
        e.store (false, std::memory_order_relaxed);

    partEnabled[partDrums].store (true, std::memory_order_relaxed);
    partEnabled[partPercussion].store (true, std::memory_order_relaxed);

    for (auto& v : voices)
        v = Voice();
}

RhythmPlayer::~RhythmPlayer() = default;

void RhythmPlayer::prepare (double newSampleRate, int newBlockSize)
{
    sampleRate = newSampleRate > 1000.0 ? newSampleRate : 44100.0;
    blockSize = juce::jmax (1, newBlockSize);
    mixBuffer.setSize (2, juce::jmax (4096, blockSize * 2), false, true, true);
    clearVoices();
}

void RhythmPlayer::setStyle (const RhythmStyleData* style) noexcept
{
    stylePointer.store (style, std::memory_order_release);
}

const RhythmStyleData* RhythmPlayer::getStyle() const noexcept
{
    return stylePointer.load (std::memory_order_acquire);
}

void RhythmPlayer::setPlaying (bool shouldPlay) noexcept
{
    playing.store (shouldPlay, std::memory_order_release);
}

bool RhythmPlayer::isPlaying() const noexcept
{
    return playing.load (std::memory_order_acquire);
}

void RhythmPlayer::requestSection (int sectionIndex, bool fillRequest) noexcept
{
    requestedSection.store (sectionIndex, std::memory_order_release);
    requestedFill.store (fillRequest, std::memory_order_release);
}

int RhythmPlayer::getCurrentSection() const noexcept
{
    return currentSection.load (std::memory_order_acquire);
}

int RhythmPlayer::getRequestedSection() const noexcept
{
    return requestedSection.load (std::memory_order_acquire);
}

void RhythmPlayer::setPartGain (int part, float gain) noexcept
{
    if (juce::isPositiveAndBelow (part, numRhythmParts))
        partGains[(size_t) part].store (juce::jlimit (0.0f, 1.5f, gain), std::memory_order_relaxed);
}

float RhythmPlayer::getPartGain (int part) const noexcept
{
    return juce::isPositiveAndBelow (part, numRhythmParts)
               ? partGains[(size_t) part].load (std::memory_order_relaxed)
               : 1.0f;
}

void RhythmPlayer::setPartEnabled (int part, bool enabled) noexcept
{
    if (juce::isPositiveAndBelow (part, numRhythmParts))
        partEnabled[(size_t) part].store (enabled, std::memory_order_relaxed);
}

bool RhythmPlayer::isPartEnabled (int part) const noexcept
{
    return juce::isPositiveAndBelow (part, numRhythmParts)
               && partEnabled[(size_t) part].load (std::memory_order_relaxed);
}

int RhythmPlayer::getActiveVoiceCount() const noexcept
{
    return activeVoiceCount.load (std::memory_order_relaxed);
}

int RhythmPlayer::getTriggeredNoteCount() const noexcept
{
    return triggeredNoteCount.load (std::memory_order_relaxed);
}

float RhythmPlayer::getOutputPeak() const noexcept
{
    return outputPeak.load (std::memory_order_relaxed);
}

void RhythmPlayer::clearVoices() noexcept
{
    for (auto& v : voices)
        v = Voice();

    activeVoiceCount.store (0, std::memory_order_relaxed);
    outputPeak.store (0.0f, std::memory_order_relaxed);
}

void RhythmPlayer::resetForStyle (const RhythmStyleData* style) noexcept
{
    clearVoices();
    audioStyle = style;
    currentIndex = -1;
    fillReturnIndex = -1;
    tickPos = 0.0;

    if (style != nullptr)
    {
        const int mainIndex = style->findSection (RhythmSectionRole::main, 0);
        currentIndex = mainIndex >= 0 ? mainIndex : 0;
        if (! style->sections.empty())
            currentIndex = juce::jlimit (0, (int) style->sections.size() - 1, currentIndex);
        fillReturnIndex = currentIndex;
        currentSection.store (currentIndex, std::memory_order_release);
    }
    else
    {
        currentSection.store (-1, std::memory_order_release);
    }

    sectionEvents.clear();
}

bool RhythmPlayer::applyPendingRequest (const RhythmStyleData* style, bool atSectionEnd) noexcept
{
    if (style == nullptr || style->sections.empty())
        return false;

    if (! atSectionEnd)
    {
        if (currentIndex < 0 || currentIndex >= (int) style->sections.size())
            return false;

        const auto role = style->sections[(size_t) currentIndex].role;
        if (role == RhythmSectionRole::ending)
            return false;
    }

    const int req = requestedSection.exchange (-1, std::memory_order_acq_rel);
    const bool isFill = requestedFill.exchange (false, std::memory_order_acq_rel);

    if (req >= 0 && req < (int) style->sections.size())
    {
        const auto& wanted = style->sections[(size_t) req];
        if (isFill || wanted.role == RhythmSectionRole::fill)
        {
            if (currentIndex >= 0 && currentIndex < (int) style->sections.size()
                && style->sections[(size_t) currentIndex].role == RhythmSectionRole::main)
                fillReturnIndex = currentIndex;
        }
        else if (wanted.role == RhythmSectionRole::main)
        {
            fillReturnIndex = req;
        }
        else
        {
            fillReturnIndex = -1;
        }

        currentIndex = req;
        tickPos = 0.0;
        currentSection.store (currentIndex, std::memory_order_release);
        return true;
    }

    if (! atSectionEnd)
        return false;

    if (currentIndex < 0 || currentIndex >= (int) style->sections.size())
    {
        const int mainIndex = style->findSection (RhythmSectionRole::main, 0);
        currentIndex = mainIndex >= 0 ? mainIndex : 0;
        tickPos = 0.0;
        currentSection.store (currentIndex, std::memory_order_release);
        return true;
    }

    const auto& sec = style->sections[(size_t) currentIndex];

    if (sec.role == RhythmSectionRole::ending)
    {
        playing.store (false, std::memory_order_release);
        clearVoices();
        const int mainIndex = style->findSection (RhythmSectionRole::main, 0);
        currentIndex = mainIndex >= 0 ? mainIndex : 0;
        fillReturnIndex = currentIndex;
        tickPos = 0.0;
        currentSection.store (currentIndex, std::memory_order_release);
        return true;
    }

    if (sec.role == RhythmSectionRole::fill)
    {
        int next = fillReturnIndex;
        if (next < 0 || next >= (int) style->sections.size()
            || style->sections[(size_t) next].role == RhythmSectionRole::fill)
        {
            const int mainIndex = style->findSection (RhythmSectionRole::main, 0);
            next = mainIndex >= 0 ? mainIndex : 0;
        }

        currentIndex = next;
        fillReturnIndex = currentIndex;
        tickPos = 0.0;
        currentSection.store (currentIndex, std::memory_order_release);
        return true;
    }

    if (sec.role == RhythmSectionRole::intro)
    {
        const int mainIndex = style->findSection (RhythmSectionRole::main, 0);
        currentIndex = mainIndex >= 0 ? mainIndex : currentIndex;
        fillReturnIndex = currentIndex;
        tickPos = 0.0;
        currentSection.store (currentIndex, std::memory_order_release);
        return true;
    }

    // Main/other section loops forever.
    if (sec.role == RhythmSectionRole::main)
        fillReturnIndex = currentIndex;

    tickPos = 0.0;
    return true;
}

void RhythmPlayer::triggerDrum (int part, int noteNumber, int velocity, int delaySamples,
                                float noteVolume, float pan) noexcept
{
    if (kit == nullptr || ! kit->loaded)
        return;

    const auto* pcm = kit->drumFor (noteNumber);
    if (pcm == nullptr || pcm->size() < 4)
        return;

    Voice* target = nullptr;

    for (auto& v : voices)
    {
        if (! v.active)
        {
            target = &v;
            break;
        }
    }

    if (target == nullptr)
    {
        // steal the voice closest to finishing
        double best = -1.0;
        for (auto& v : voices)
        {
            const double remain = (v.endPos - v.pos) / juce::jmax (0.05, v.step);
            if (best < 0.0 || remain < best)
            {
                best = remain;
                target = &v;
            }
        }
    }

    if (target == nullptr)
        return;

    const float gain = partGains[(size_t) part].load (std::memory_order_relaxed)
                       * baseGainForPart (part)
                       * kit->drumGainFor (noteNumber)
                       * juce::jlimit (0.0f, 1.0f, noteVolume)
                       * velocityGain (velocity);

    Voice v;
    v.active = true;
    v.drum = true;
    v.delay = juce::jmax (0, delaySamples);
    v.part = part;
    v.pcm = pcm;
    v.pos = 0.0;
    v.step = kit->sourceRate / juce::jmax (100.0, sampleRate);
    v.endPos = (double) pcm->size() - 1.0;
    v.fadePos = std::max (0.0, v.endPos - 400.0 * v.step);
    v.gain = gain;
    panGains (pan, v.panLeft, v.panRight);
    *target = v;
    triggeredNoteCount.fetch_add (1, std::memory_order_relaxed);
}

void RhythmPlayer::triggerPitched (int part, int accType, int program, int noteNumber,
                                   int velocity, int durationTicks, double ticksPerSample,
                                   int delaySamples, float noteVolume, float pan) noexcept
{
    if (kit == nullptr || ! kit->loaded)
        return;

    const int fallbackProgram = defaultGmForAccType (accType);
    const int wantedProgram = program >= 0 ? program : fallbackProgram;
    const auto* p = kit->pitchedFor (wantedProgram, fallbackProgram, noteNumber);
    if (p == nullptr || p->pcm.size() < 8)
        return;

    Voice* target = nullptr;

    for (auto& v : voices)
    {
        if (! v.active)
        {
            target = &v;
            break;
        }
    }

    if (target == nullptr)
    {
        double best = -1.0;
        for (auto& v : voices)
        {
            const double remain = (v.endPos - v.pos) / juce::jmax (0.05, v.step);
            if (best < 0.0 || remain < best)
            {
                best = remain;
                target = &v;
            }
        }
    }

    if (target == nullptr)
        return;

    const double pitchRatio = std::pow (2.0, (double) (noteNumber - p->root) / 12.0);
    const double step = (kit->sourceRate / juce::jmax (100.0, sampleRate)) * pitchRatio;

    double endPos = (double) p->pcm.size() - 1.0;
    if (durationTicks > 0 && ticksPerSample > 1.0e-9)
    {
        const double durSamples = (double) durationTicks / ticksPerSample;
        const double durPos = durSamples * step;
        endPos = std::min (endPos, std::max (1.0, durPos + kit->sourceRate * 0.08));
    }

    const float gain = partGains[(size_t) part].load (std::memory_order_relaxed)
                       * baseGainForPart (part)
                       * juce::jlimit (0.0f, 1.0f, noteVolume)
                       * velocityGain (velocity);

    Voice v;
    v.active = true;
    v.drum = false;
    v.delay = juce::jmax (0, delaySamples);
    v.part = part;
    v.pcm = &p->pcm;
    v.pos = 0.0;
    v.step = step;
    v.endPos = endPos;
    v.fadePos = std::max (0.0, endPos - 420.0 * step);
    v.gain = gain;
    panGains (pan, v.panLeft, v.panRight);
    *target = v;
    triggeredNoteCount.fetch_add (1, std::memory_order_relaxed);
}

void RhythmPlayer::triggerNote (const RhythmStyleData* style, const RhythmNote& note,
                                double ticksPerSample, int delaySamples) noexcept
{
    if (style == nullptr || ! juce::isPositiveAndBelow (note.part, numRhythmParts))
        return;

    if (! partEnabled[(size_t) note.part].load (std::memory_order_relaxed))
        return;

    if (note.part == partDrums || note.part == partPercussion)
        triggerDrum (note.part, note.note, note.velocity, delaySamples, note.volume, note.pan);
    else
        triggerPitched (note.part, note.accType, note.program, note.note, note.velocity,
                        note.duration, ticksPerSample, delaySamples, note.volume, note.pan);
}

void RhythmPlayer::renderVoices (float* left, float* right, int startSample, int count) noexcept
{
    if (left == nullptr || right == nullptr || count <= 0)
        return;

    constexpr float toFloat = 1.0f / 32768.0f;

    for (auto& v : voices)
    {
        if (! v.active || v.pcm == nullptr)
            continue;

        int i = startSample;
        const int endSample = startSample + count;

        if (v.delay > 0)
        {
            const int skip = std::min (v.delay, endSample - i);
            v.delay -= skip;
            i += skip;
        }

        const int pcmSize = (int) v.pcm->size();

        for (; i < endSample; ++i)
        {
            const int idx = (int) v.pos;
            if (idx < 0 || idx + 1 >= pcmSize || v.pos >= v.endPos)
            {
                v.active = false;
                break;
            }

            const float fr = (float) (v.pos - (double) idx);
            const float a = (float) (*v.pcm)[(size_t) idx];
            const float b = (float) (*v.pcm)[(size_t) (idx + 1)];
            float sample = (a + (b - a) * fr) * toFloat;

            if (v.pos > v.fadePos && v.endPos > v.fadePos)
            {
                const float x = (float) juce::jlimit (0.0, 1.0, (v.endPos - v.pos) / (v.endPos - v.fadePos));
                sample *= x * x;
            }

            const float value = sample * v.gain;
            const float l = value * v.panLeft;
            const float r = value * v.panRight;
            left[i] += l;
            right[i] += r;
            blockRenderPeak = std::max (blockRenderPeak, std::max (std::abs (l), std::abs (r)));

            v.pos += v.step;
            if (v.pos >= v.endPos)
            {
                v.active = false;
                break;
            }
        }
    }
}

void RhythmPlayer::process (juce::AudioBuffer<float>& output, int numSamples, double bpm) noexcept
{
    if (numSamples <= 0 || output.getNumChannels() < 2)
        return;

    const RhythmStyleData* style = stylePointer.load (std::memory_order_acquire);

    if (style != audioStyle)
        resetForStyle (style);

    if (style == nullptr || style->sections.empty())
    {
        clearVoices();
        wasPlaying = false;
        return;
    }

    if (! playing.load (std::memory_order_acquire))
    {
        if (wasPlaying)
        {
            clearVoices();
            wasPlaying = false;
        }

        // Selection while stopped takes effect immediately for the next Play.
        const int req = requestedSection.exchange (-1, std::memory_order_acq_rel);
        const bool isFill = requestedFill.exchange (false, std::memory_order_acq_rel);
        if (req >= 0 && req < (int) style->sections.size())
        {
            currentIndex = req;
            tickPos = 0.0;
            const auto& sec = style->sections[(size_t) currentIndex];
            if (isFill || sec.role == RhythmSectionRole::fill)
            {
                const int mainIndex = style->findSection (RhythmSectionRole::main, 0);
                fillReturnIndex = mainIndex >= 0 ? mainIndex : 0;
            }
            else if (sec.role == RhythmSectionRole::main)
            {
                fillReturnIndex = currentIndex;
            }
            else
            {
                fillReturnIndex = -1;
            }
            currentSection.store (currentIndex, std::memory_order_release);
        }

        activeVoiceCount.store (0, std::memory_order_relaxed);
        outputPeak.store (0.0f, std::memory_order_relaxed);
        return;
    }

    if (! wasPlaying)
    {
        wasPlaying = true;
        tickPos = 0.0;
        clearVoices();

        if (currentIndex < 0 || currentIndex >= (int) style->sections.size())
        {
            const int mainIndex = style->findSection (RhythmSectionRole::main, 0);
            currentIndex = mainIndex >= 0 ? mainIndex : 0;
            currentSection.store (currentIndex, std::memory_order_release);
        }

        const auto role = style->sections[(size_t) currentIndex].role;
        if (role == RhythmSectionRole::ending)
        {
            const int mainIndex = style->findSection (RhythmSectionRole::main, 0);
            currentIndex = mainIndex >= 0 ? mainIndex : 0;
            currentSection.store (currentIndex, std::memory_order_release);
        }

        if (style->sections[(size_t) currentIndex].role == RhythmSectionRole::main)
            fillReturnIndex = currentIndex;
        else if (fillReturnIndex < 0)
        {
            const int mainIndex = style->findSection (RhythmSectionRole::main, 0);
            fillReturnIndex = mainIndex >= 0 ? mainIndex : 0;
        }

        // Consume any queued selection before starting.
        if (applyPendingRequest (style, false))
            tickPos = 0.0;
    }

    if (mixBuffer.getNumSamples() < numSamples)
        return;

    float* left = mixBuffer.getWritePointer (0);
    float* right = mixBuffer.getWritePointer (1);
    juce::FloatVectorOperations::clear (left, numSamples);
    juce::FloatVectorOperations::clear (right, numSamples);
    blockRenderPeak = 0.0f;

    const double safeBpm = juce::jlimit (30.0, 300.0, bpm);
    const double safePpq = (double) juce::jmax (1, style->ppq);
    const double ticksPerSample = safeBpm * safePpq / (60.0 * juce::jmax (100.0, sampleRate));
    if (ticksPerSample <= 1.0e-12)
    {
        activeVoiceCount.store (0, std::memory_order_relaxed);
        outputPeak.store (0.0f, std::memory_order_relaxed);
        return;
    }

    int remaining = numSamples;
    int outputOffset = 0;
    int guard = 0;

    while (remaining > 0 && playing.load (std::memory_order_acquire) && ++guard < 512)
    {
        if (currentIndex < 0 || currentIndex >= (int) style->sections.size())
        {
            const int mainIndex = style->findSection (RhythmSectionRole::main, 0);
            currentIndex = mainIndex >= 0 ? mainIndex : 0;
            tickPos = 0.0;
            currentSection.store (currentIndex, std::memory_order_release);
        }

        const auto& sec = style->sections[(size_t) currentIndex];
        const double length = (double) juce::jmax (1, sec.lengthTicks);
        const double bar = (double) juce::jmax (1, style->barTicks);

        // Move to the next bar line (or section end) in small sample-accurate chunks.
        double nextBoundary = (std::floor ((tickPos + 1.0e-7) / bar) + 1.0) * bar;
        if (nextBoundary > length - 1.0e-7 || nextBoundary <= tickPos + 1.0e-7)
            nextBoundary = length;

        const bool atSectionEnd = nextBoundary >= length - 1.0e-7;
        const double ticksToBoundary = juce::jmax (1.0e-7, nextBoundary - tickPos);
        int chunk = (int) std::ceil (ticksToBoundary / ticksPerSample);
        chunk = juce::jlimit (1, remaining, chunk);

        const double chunkEndTick = tickPos + (double) chunk * ticksPerSample;

        // Collect and trigger events in this chunk (notes are sorted by tick).
        for (const auto& note : sec.notes)
        {
            const double nt = (double) note.tick;
            if (nt + 1.0e-9 < tickPos)
                continue;
            if (nt >= chunkEndTick - (atSectionEnd ? 1.0e-7 : 0.0))
                continue;

            int delay = (int) std::floor ((nt - tickPos) / ticksPerSample);
            delay = juce::jlimit (0, chunk - 1, delay);
            triggerNote (style, note, ticksPerSample, delay);
        }

        renderVoices (left, right, outputOffset, chunk);

        outputOffset += chunk;
        remaining -= chunk;
        tickPos += (double) chunk * ticksPerSample;

        if (tickPos >= nextBoundary - 1.0e-6)
        {
            tickPos = nextBoundary;

            if (atSectionEnd)
            {
                applyPendingRequest (style, true);
            }
            else
            {
                const int pending = requestedSection.load (std::memory_order_acquire);
                if (pending >= 0)
                {
                    // Switch at this bar line; start the requested section at tick 0.
                    if (applyPendingRequest (style, false))
                        tickPos = 0.0;
                }
            }
        }
    }

    // Add the rhythm through its own soft limiter so stacked drum/percussion/
    // chord hits can never clip or push the plugin/metronome mix into clipping.
    float* outL = output.getWritePointer (0);
    float* outR = output.getWritePointer (1);
    float peak = 0.0f;

    auto softClip = [] (float x) noexcept
    {
        const float ax = std::abs (x);
        if (ax <= 0.75f)
            return x;

        const float y = 0.75f + 0.25f * std::tanh ((ax - 0.75f) / 0.25f);
        return x < 0.0f ? -y : y;
    };

    for (int i = 0; i < numSamples; ++i)
    {
        peak = std::max (peak, std::max (std::abs (left[i]), std::abs (right[i])));
        outL[i] += softClip (left[i]);
        outR[i] += softClip (right[i]);
    }

    int active = 0;
    for (const auto& v : voices)
        if (v.active)
            ++active;

    activeVoiceCount.store (active, std::memory_order_relaxed);
    outputPeak.store (std::max (blockRenderPeak, peak), std::memory_order_relaxed);
}

} // namespace surface
