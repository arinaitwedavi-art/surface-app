#include "Rhythm.h"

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
                        markers.push_back ({ tick, text });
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
                pos += 1;
                continue;
            }

            if (pos + 2 > trackEnd)
                break;

            const int d1 = data[pos];
            const int d2 = data[pos + 1];
            pos += 2;

            const int key = (channel << 7) | juce::jlimit (0, 127, d1);

            if (type == 0x90 && d2 > 0)
            {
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

    std::sort (rawNotes.begin(), rawNotes.end(),
               [] (const RawNote& a, const RawNote& b) { return a.start < b.start; });

    for (size_t i = 0; i < sections.size(); ++i)
    {
        const int64_t start = sections[i].tick;
        const int64_t end = (i + 1 < sections.size()) ? sections[i + 1].tick : maxTick;

        if (end <= start)
            continue;

        RhythmSection sec;
        sec.name = sections[i].name;
        sec.role = sections[i].role;
        sec.letter = sections[i].letter;
        sec.lengthTicks = (int) juce::jlimit<int64_t> (1, std::numeric_limits<int>::max() / 4, end - start);

        auto it = std::lower_bound (rawNotes.begin(), rawNotes.end(), start,
                                    [] (const RawNote& n, int64_t value) { return n.start < value; });

        for (; it != rawNotes.end() && it->start < end; ++it)
        {
            const int part = rhythmPartForChannel (it->channel);
            if (part < 0)
                continue;

            RhythmNote rn;
            rn.tick = (int) (it->start - start);
            rn.duration = (int) juce::jlimit<int64_t> (1, sec.lengthTicks - rn.tick, it->duration);
            rn.channel = it->channel;
            rn.note = it->note;
            rn.velocity = it->velocity;
            rn.part = part;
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
    std::array<std::vector<Pitched>, 4> pitched;
    std::map<int, std::vector<int16_t>> drums;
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
        if (bankCount != 4)
            return false;

        for (uint32_t b = 0; b < bankCount; ++b)
        {
            if (! need (8)) return false;
            (void) u16(); // program, kept for documentation / future
            (void) u16();
            const uint32_t roots = u32();
            if (roots > 64) return false;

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
                    pitched[b].push_back (std::move (p));
            }
        }

        loaded = true;
        return true;
    }

    const std::vector<int16_t>* drumFor (int note) const
    {
        const auto it = drums.find (note);
        if (it != drums.end())
            return &it->second;

        // Some XG notes (e.g. 86/87) are silent; try nearby notes of same family.
        for (int delta = 1; delta <= 3; ++delta)
        {
            auto lo = drums.find (note - delta);
            if (lo != drums.end()) return &lo->second;
            auto hi = drums.find (note + delta);
            if (hi != drums.end()) return &hi->second;
        }

        return nullptr;
    }

    const Pitched* pitchedFor (int bank, int note) const
    {
        if (! juce::isPositiveAndBelow (bank, 4))
            return nullptr;

        const auto& list = pitched[(size_t) bank];
        const Pitched* best = nullptr;
        int bestDist = 1000;

        for (const auto& p : list)
        {
            const int d = std::abs (p.root - note);
            if (d < bestDist)
            {
                bestDist = d;
                best = &p;
            }
        }

        return best;
    }
};

RhythmPlayer::RhythmPlayer()
{
    kit = std::make_unique<Kit>();
    const bool loaded = kit->load();

    int pitchedRootCount = 0;
    for (const auto& bank : kit->pitched)
        pitchedRootCount += (int) bank.size();

    juce::Logger::writeToLog (juce::String ("[surface] rhythm kit ")
                              + (loaded ? "loaded" : "FAILED")
                              + ": drums=" + juce::String ((int) kit->drums.size())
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

void RhythmPlayer::clearVoices() noexcept
{
    for (auto& v : voices)
        v = Voice();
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

void RhythmPlayer::triggerDrum (int part, int noteNumber, int velocity, int delaySamples) noexcept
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

    const float vel = juce::jlimit (0.0f, 1.0f, (float) velocity / 127.0f);
    const float gain = partGains[(size_t) part].load (std::memory_order_relaxed) * 0.72f * (0.35f + 0.65f * vel);

    Voice v;
    v.active = true;
    v.drum = true;
    v.delay = juce::jmax (0, delaySamples);
    v.part = part;
    v.pcm = pcm;
    v.pos = 0.0;
    v.step = kit->sourceRate / juce::jmax (100.0, sampleRate);
    v.endPos = (double) pcm->size() - 1.0;
    v.fadePos = v.endPos;
    v.gain = gain;
    *target = v;
}

void RhythmPlayer::triggerPitched (int part, int noteNumber, int velocity, int durationTicks,
                                   double ticksPerSample, int delaySamples) noexcept
{
    if (kit == nullptr || ! kit->loaded)
        return;

    const int bank = part == partBass ? 0 : part == partChords ? 1 : part == partPad ? 2 : 3;
    const auto* p = kit->pitchedFor (bank, noteNumber);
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
        endPos = std::min (endPos, std::max (1.0, durPos + step * (sampleRate * 0.08)));
    }

    const float vel = juce::jlimit (0.0f, 1.0f, (float) velocity / 127.0f);
    const float gain = partGains[(size_t) part].load (std::memory_order_relaxed) * 0.62f * (0.35f + 0.65f * vel);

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
    *target = v;
}

void RhythmPlayer::triggerNote (const RhythmStyleData* style, const RhythmNote& note,
                                double ticksPerSample, int delaySamples) noexcept
{
    if (style == nullptr || ! juce::isPositiveAndBelow (note.part, numRhythmParts))
        return;

    if (! partEnabled[(size_t) note.part].load (std::memory_order_relaxed))
        return;

    if (note.part == partDrums || note.part == partPercussion)
        triggerDrum (note.part, note.note, note.velocity, delaySamples);
    else
        triggerPitched (note.part, note.note, note.velocity, note.duration, ticksPerSample, delaySamples);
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

            sample *= v.gain;
            left[i] += sample;
            right[i] += sample;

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

    float* left = output.getWritePointer (0);
    float* right = output.getWritePointer (1);

    const double safeBpm = juce::jlimit (30.0, 300.0, bpm);
    const double safePpq = (double) juce::jmax (1, style->ppq);
    const double ticksPerSample = safeBpm * safePpq / (60.0 * juce::jmax (100.0, sampleRate));
    if (ticksPerSample <= 1.0e-12)
        return;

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
}

} // namespace surface
