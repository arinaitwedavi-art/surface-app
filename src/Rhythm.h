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
    numRhythmParts
};

int rhythmPartForChannel (int midiChannel) noexcept;
const char* rhythmPartName (int part) noexcept;

// Shared fader law for the Drums/Percussion rhythm buses: UI level 0..1 maps to
// gain 0..1.8 with unity at 0.75 (matching the Windows fader and phone panel).
float rhythmGainForLevel (float level) noexcept;
float rhythmLevelForGain (float gain) noexcept;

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
    int part = -1;          // Drum or percussion part (0..1)
    int kit = 0;            // SoundFont drum kit program
    float volume = 1.0f;    // SInt CC7 channel volume as linear gain
    float pan = 0.0f;       // -1 (left) .. +1 (right)
    float reverbSend = 0.4f;
    float chorusSend = 0.0f;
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
    void requestStop() noexcept;
    bool isStopPending() const noexcept;

    // Lazy drum-kit loading (load outside the audio lock, swap under it).
    struct Kit
    {
        struct Stereo
        {
            std::vector<int16_t> pcm;   // interleaved left/right frames
            int frames = 0;
        };

        struct DrumSet
        {
            std::map<int, Stereo> drums;
            std::map<int, float> drumLevel;
        };

        double sourceRate = 44100.0;
        std::map<int, DrumSet> sets;
        bool loaded = false;

        bool load();
        const DrumSet* setFor (int kitProgram) const;
        float drumGainFor (int kitProgram, int note) const;
        const Stereo* drumFor (int kitProgram, int note) const;
    };

    static std::unique_ptr<Kit> createLoadedKit();
    std::unique_ptr<Kit> replaceKit (std::unique_ptr<Kit> newKit) noexcept;
    bool isKitLoaded() const noexcept;

    // Reverb presets for the rhythm bus only.
    static int numReverbPresets() noexcept;
    static juce::StringArray getReverbPresetNames();
    void setReverbPreset (int index) noexcept;
    int getReverbPreset() const noexcept;

    // Starts the section at the next bar line while playing. While stopped it
    // selects the section for the next Play.
    void requestSection (int sectionIndex, bool fillRequest) noexcept;
    int getCurrentSection() const noexcept;
    int getRequestedSection() const noexcept;

    void setPartGain (int part, float gain) noexcept;
    float getPartGain (int part) const noexcept;
    void setPartEnabled (int part, bool enabled) noexcept;
    bool isPartEnabled (int part) const noexcept;

    // Lightweight audio-thread diagnostics (safe to poll from the UI thread).
    int getActiveVoiceCount() const noexcept;
    int getTriggeredNoteCount() const noexcept;
    float getOutputPeak() const noexcept;

private:
    struct Voice
    {
        bool active = false;
        int delay = 0;
        int part = -1;
        const std::vector<int16_t>* pcm = nullptr;   // interleaved stereo L/R frames
        double pos = 0.0;
        double step = 1.0;
        double endPos = 0.0;
        double fadePos = 0.0;
        float gain = 0.0f;
        float panLeft = 1.0f;
        float panRight = 1.0f;
        float reverbSend = 0.0f;
        float chorusSend = 0.0f;
    };

    struct Event
    {
        double tick = 0.0;
        int part = -1;
        int note = 60;
        int velocity = 100;
        int duration = 0;
    };

    static constexpr int maxVoices = 160;

    void resetForStyle (const RhythmStyleData* style) noexcept;
    void clearVoices() noexcept;
    bool applyPendingRequest (const RhythmStyleData* style, bool atSectionEnd) noexcept;
    void triggerNote (const RhythmStyleData* style, const RhythmNote& note,
                      double ticksPerSample, int delaySamples) noexcept;
    void triggerDrum (int part, int kitProgram, int noteNumber, int velocity, int delaySamples,
                      float noteVolume, float pan, float reverbSend, float chorusSend) noexcept;
    void renderVoices (float* left, float* right, float* revLeft, float* revRight,
                       float* choLeft, float* choRight, int startSample, int count) noexcept;
    void processChorus (float* left, float* right, int numSamples) noexcept;
    void applyReverbPreset (int index) noexcept;

    double sampleRate = 44100.0;
    int blockSize = 512;
    std::unique_ptr<Kit> kit;
    juce::AudioBuffer<float> mixBuffer;
    juce::AudioBuffer<float> reverbSendBuffer;
    juce::AudioBuffer<float> chorusSendBuffer;
    juce::Reverb reverb;
    std::vector<float> chorusDelayL;
    std::vector<float> chorusDelayR;
    int chorusWritePos = 0;
    double chorusPhase = 0.0;

    std::atomic<const RhythmStyleData*> stylePointer { nullptr };
    std::atomic<bool> playing { false };
    std::atomic<bool> stopRequested { false };
    std::atomic<int> requestedSection { -1 };
    std::atomic<bool> requestedFill { false };
    std::atomic<int> currentSection { -1 };
    std::atomic<int> reverbPresetRequest { -1 };
    std::atomic<int> activeReverbPreset { 3 };
    float reverbReturnGain = 0.45f;
    int lastMainIndex = -1;

    std::array<std::atomic<float>, (size_t) numRhythmParts> partGains;
    std::array<std::atomic<bool>, (size_t) numRhythmParts> partEnabled;

    std::atomic<int> activeVoiceCount { 0 };
    std::atomic<int> triggeredNoteCount { 0 };
    std::atomic<float> outputPeak { 0.0f };

    // audio-thread state
    const RhythmStyleData* audioStyle = nullptr;
    int currentIndex = -1;
    int fillReturnIndex = -1;
    double tickPos = 0.0;
    bool wasPlaying = false;
    float blockRenderPeak = 0.0f;
    std::vector<Event> sectionEvents;
    std::array<Voice, maxVoices> voices;
};

} // namespace surface
