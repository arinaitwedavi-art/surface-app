#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <vector>

namespace surface
{

enum RhythmPart
{
    partDrums = 0,
    partPercussion,
    partBass,
    partChords,
    partPad,
    partPhrase1,
    partPhrase2,
    numRhythmParts
};

int rhythmPartForChannel (int midiChannel) noexcept;
const char* rhythmPartName (int part) noexcept;

enum class RhythmSectionRole
{
    intro = 0,
    main,
    fill,
    ending
};

struct RhythmNote
{
    int tick = 0;
    int duration = 0;
    int channel = 1;
    int note = 60;
    int velocity = 100;
    int part = -1;
};

struct RhythmSection
{
    juce::String name;
    RhythmSectionRole role = RhythmSectionRole::main;
    int letter = 0;          // A=0 .. D=3
    int lengthTicks = 1920;
    std::vector<RhythmNote> notes;
};

struct RhythmStyleData
{
    juce::String name;
    juce::String path;
    int ppq = 480;
    int timeSigNum = 4;
    int timeSigDen = 4;
    int barTicks = 1920;
    std::vector<RhythmSection> sections;

    int findSection (RhythmSectionRole role, int letter) const noexcept;
    int findFirstFill (int mainLetter) const noexcept;
    bool hasPart (int part) const noexcept;
};

class RhythmStyleLoader
{
public:
    static bool load (const juce::File& file, std::shared_ptr<RhythmStyleData>& out,
                      juce::String& error);
};

// Audio-thread rhythm sequencer with a built-in, rate-independent sample kit.
// All sample data comes from JJazzLab's SoundFont, baked into the Surface
// binary so no installed JJazzLab files are needed at runtime.
class RhythmPlayer
{
public:
    RhythmPlayer();
    ~RhythmPlayer();

    void prepare (double newSampleRate, int newBlockSize);

    // Message-thread style ownership stays with Engine; the player only reads
    // immutable style data through this atomic pointer.
    void setStyle (const RhythmStyleData* style) noexcept;
    const RhythmStyleData* getStyle() const noexcept;

    void process (juce::AudioBuffer<float>& output, int numSamples, double bpm) noexcept;

    void setPlaying (bool shouldPlay) noexcept;
    bool isPlaying() const noexcept;

    // Starts the section at the next bar line while playing. While stopped it
    // selects the section for the next Play.
    void requestSection (int sectionIndex, bool fillRequest) noexcept;
    int getCurrentSection() const noexcept;
    int getRequestedSection() const noexcept;

    void setPartGain (int part, float gain) noexcept;
    float getPartGain (int part) const noexcept;
    void setPartEnabled (int part, bool enabled) noexcept;
    bool isPartEnabled (int part) const noexcept;

private:
    struct Kit;

    struct Voice
    {
        bool active = false;
        bool drum = false;
        bool released = false;
        int delay = 0;
        int part = -1;
        const std::vector<int16_t>* pcm = nullptr;
        double pos = 0.0;
        double step = 1.0;
        double endPos = 0.0;
        double fadePos = 0.0;
        float gain = 0.0f;
    };

    struct Event
    {
        double tick = 0.0;
        int part = -1;
        int note = 60;
        int velocity = 100;
        int duration = 0;
    };

    static constexpr int maxVoices = 64;

    void resetForStyle (const RhythmStyleData* style) noexcept;
    void clearVoices() noexcept;
    bool applyPendingRequest (const RhythmStyleData* style, bool atSectionEnd) noexcept;
    void triggerNote (const RhythmStyleData* style, const RhythmNote& note,
                      double ticksPerSample, int delaySamples) noexcept;
    void triggerDrum (int part, int noteNumber, int velocity, int delaySamples) noexcept;
    void triggerPitched (int part, int noteNumber, int velocity, int durationTicks,
                         double ticksPerSample, int delaySamples) noexcept;
    void renderVoices (float* left, float* right, int startSample, int count) noexcept;

    double sampleRate = 44100.0;
    int blockSize = 512;
    std::unique_ptr<Kit> kit;

    std::atomic<const RhythmStyleData*> stylePointer { nullptr };
    std::atomic<bool> playing { false };
    std::atomic<int> requestedSection { -1 };
    std::atomic<bool> requestedFill { false };
    std::atomic<int> currentSection { -1 };

    std::array<std::atomic<float>, (size_t) numRhythmParts> partGains;
    std::array<std::atomic<bool>, (size_t) numRhythmParts> partEnabled;

    // audio-thread state
    const RhythmStyleData* audioStyle = nullptr;
    int currentIndex = -1;
    int fillReturnIndex = -1;
    double tickPos = 0.0;
    bool wasPlaying = false;
    std::vector<Event> sectionEvents;
    std::array<Voice, maxVoices> voices;
};

} // namespace surface
