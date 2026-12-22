#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include "Metronome.h"
#include "Rhythm.h"

#include <atomic>
#include <bitset>
#include <functional>
#include <map>
#include <memory>
#include <vector>
#include <array>

namespace surface
{

class Node
{
public:
    Node (int nodeId, juce::String nodeName, juce::Colour nodeColour)
        : id (nodeId), name (std::move (nodeName)), colour (nodeColour), mixColour (nodeColour)
    {
    }

    virtual ~Node() = default;

    int getId() const noexcept { return id; }
    const juce::String& getName() const noexcept { return name; }
    void setName (juce::String newName) { name = std::move (newName); }
    juce::Colour getColour() const noexcept { return colour; }
    void setColour (juce::Colour newColour) { colour = newColour; }
    bool isColourOverridden() const noexcept { return colourOverridden; }
    void setColourOverridden (bool shouldOverride) noexcept { colourOverridden = shouldOverride; }
    juce::Colour getMixColour() const noexcept { return mixColour; }
    void setMixColour (juce::Colour newColour) noexcept { mixColour = newColour; }
    bool isMixColourOverridden() const noexcept { return mixColourOverridden; }
    void setMixColourOverridden (bool shouldOverride) noexcept { mixColourOverridden = shouldOverride; }

    virtual bool isInput() const { return false; }
    virtual bool isOutput() const { return false; }
    virtual bool isMidiOutput() const { return false; }
    virtual bool isMidiInput() const { return false; }

    virtual void prepare (double sampleRate, int blockSize) = 0;
    virtual void process (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) = 0;
    virtual void reset() {}

    virtual int getNumParameters() const { return 0; }
    virtual juce::String getParameterName (int) const { return {}; }
    virtual float getParameterValue (int) const { return 0.0f; }
    virtual void setParameterValue (int, float) {}

    void updatePeak (const juce::AudioBuffer<float>& audio, int numSamples) noexcept;
    float getPeak (int channel) const noexcept;

    std::atomic<float> gain { 1.0f };
    std::atomic<bool> bypassed { false };
    std::atomic<bool> muted { false };
    std::atomic<bool> soloed { false };

    juce::AudioBuffer<float> buffer;
    juce::MidiBuffer midiBuffer;

protected:
    void setBufferSize (int channels, int samples)
    {
        buffer.setSize (channels, samples, false, true, true);
        midiBuffer.ensureSize (8192);
    }

private:
    int id;
    juce::String name;
    juce::Colour colour;
    bool colourOverridden = false;
    juce::Colour mixColour;
    bool mixColourOverridden = false;

    std::atomic<float> peakL { 0.0f };
    std::atomic<float> peakR { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Node)
};

class InputNode : public Node
{
public:
    explicit InputNode (int nodeId)
        : Node (nodeId, "Input", juce::Colour (0xff2dd4bf))
    {
    }

    bool isInput() const override { return true; }

    void prepare (double, int blockSize) override
    {
        setBufferSize (2, blockSize);
    }

    void process (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
};

class OutputNode : public Node
{
public:
    explicit OutputNode (int nodeId)
        : Node (nodeId, "Output", juce::Colour (0xff2dd4bf))
    {
    }

    bool isOutput() const override { return true; }

    void prepare (double, int blockSize) override
    {
        setBufferSize (2, blockSize);
    }

    void process (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
};

// collects MIDI travelling through the graph and hands it to a hardware port
class MidiOutputNode : public Node
{
public:
    explicit MidiOutputNode (int nodeId)
        : Node (nodeId, "MIDI Out", juce::Colour (0xfffbbf24))
    {
    }

    bool isMidiOutput() const override { return true; }

    void prepare (double, int blockSize) override
    {
        setBufferSize (2, blockSize);
    }

    void process (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
};

// one hardware keyboard feeding the graph on its own
class MidiInputNode : public Node
{
public:
    MidiInputNode (int nodeId, juce::String identifier, juce::String deviceName)
        : Node (nodeId, std::move (deviceName), juce::Colour (0xff22d3ee)),
          deviceId (std::move (identifier))
    {
    }

    bool isMidiInput() const override { return true; }
    const juce::String& getDeviceId() const noexcept { return deviceId; }

    void prepare (double, int blockSize) override
    {
        setBufferSize (2, blockSize);
    }

    void process (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}

private:
    juce::String deviceId;
};

class PluginNode : public Node
{
public:
    PluginNode (int nodeId, std::unique_ptr<juce::AudioPluginInstance> instance, juce::Colour nodeColour);

    juce::AudioPluginInstance* getInstance() const noexcept { return plugin.get(); }
    juce::PluginDescription getDescription() const;
    juce::String getFormatName() const;
    bool isInstrument() const;

    void prepare (double sampleRate, int blockSize) override;
    void process (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override;
    void reset() override;

    int getNumParameters() const override;
    int getParameterCount() const;
    juce::String getParameterName (int index) const override;
    float getParameterValue (int index) const override;
    void setParameterValue (int index, float value) override;

private:
    juce::AudioProcessorParameter* getParameter (int index) const;

    std::unique_ptr<juce::AudioPluginInstance> plugin;
    juce::AudioBuffer<float> adapter;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginNode)
};

class Engine : private juce::AudioIODeviceCallback,
               private juce::MidiInputCallback
{
public:
    Engine();
    ~Engine() override;

    void startAudio();
    void stopAudio();

    juce::AudioDeviceManager& deviceManager() noexcept { return devices; }
    juce::MidiKeyboardState& keyboardState() noexcept { return keyboard; }
    juce::KnownPluginList& knownPlugins() noexcept { return known; }
    juce::AudioPluginFormatManager& formats() noexcept { return formatManager; }
    int getKnownPluginCount() const noexcept { return known.getNumTypes(); }

    std::vector<Node*> getNodes() const;
    Node* findNode (int nodeId) const;
    const std::vector<std::pair<int, int>>& getConnections() const noexcept { return connections; }

    int addPlugin (const juce::PluginDescription&, juce::String& error);
    int addMidiOutputNode();
    int addMidiInputNode (const juce::String& deviceId, const juce::String& deviceName);
    bool removeNode (int nodeId);
    void renameNode (int nodeId, const juce::String& newName);
    void setNodeBypassed (int nodeId, bool shouldBypass);
    bool isNodeBypassed (int nodeId) const;
    void setNodeMuted (int nodeId, bool shouldMute);
    void setNodeSoloed (int nodeId, bool shouldSolo);
    bool isNodeSoloed (int nodeId) const;
    bool anyNodeSoloed() const;

    void setNodeGain (int nodeId, float newGain);
    float getNodeGain (int nodeId) const;
    void setNodeColour (int nodeId, juce::Colour);
    void setNodeColourOverride (int nodeId, juce::Colour, bool overridden);
    void setNodeMixColourOverride (int nodeId, juce::Colour, bool overridden);

    // 16 part rows: a MIDI channel feeding one device
    static constexpr int numParts = 16;
    void setPartNode (int part, int nodeId);
    void setPartChannel (int part, int channel);
    int getPartNode (int part) const;
    int getPartChannel (int part) const;

    void setMasterGain (float newGain) noexcept { masterGain.store (newGain); }
    float getMasterGain() const noexcept { return masterGain.load(); }
    float getMasterPeak (int channel) const;
    int duplicateNode (int nodeId);
    bool connectNodes (int from, int to);
    void disconnectNodes (int from, int to);

    juce::Point<int> getNodePosition (int nodeId) const;
    void setNodePosition (int nodeId, juce::Point<int> position);

    float getMeter (int nodeId, int channel) const;
    int getSelectedNode() const noexcept { return selectedNode.load(); }
    void setSelectedNode (int nodeId) noexcept { selectedNode.store (nodeId); }

    double getCurrentSampleRate() const noexcept { return sampleRate; }
    void checkDeviceRate();
    juce::String getAudioStatus() const;

    // status bar, MIDI clock and metronome extras
    double getLastMidiActivityMs() const noexcept { return lastMidiActivityMs.load (std::memory_order_relaxed); }
    float getCpuUsage() const noexcept { return cpuUsage.load (std::memory_order_relaxed); }
    double getBlockLatencyMs() const;
    void setFollowExternalClock (bool shouldFollow) { followExternalClock.store (shouldFollow); }
    bool isFollowingExternalClock() const noexcept { return followExternalClock.load(); }
    void setSendMidiClock (bool shouldSend) { sendMidiClock.store (shouldSend); }
    bool isSendingMidiClock() const noexcept { return sendMidiClock.load(); }
    bool isClockExternal() const noexcept { return clockExternal.load (std::memory_order_relaxed); }
    void setCountInBars (int bars) { countInBars.store (juce::jlimit (0, 2, bars)); }
    int getCountInBars() const noexcept { return countInBars.load(); }
    double getEffectiveBpm() const noexcept { return effectiveBpm.load (std::memory_order_relaxed); }
    juce::String getStatusBarText() const;

    bool saveSession (const juce::File&, bool includePluginState = true);
    bool loadSession (const juce::File&, juce::String& error);
    juce::String getLastLoadWarnings() const { return lastLoadWarnings; }
    void newSession();
    bool hasUnsavedSessionChanges() const noexcept { return sessionDirty.load (std::memory_order_relaxed); }
    void clearUnsavedSessionChanges() noexcept { sessionDirty.store (false, std::memory_order_relaxed); }

    void scanPlugins (std::function<void()> onFinished);
    bool isShuttingDown() const noexcept { return shuttingDown.load(); }
    bool isScanning() const noexcept { return scanRunning.load(); }
    void sendMidiMessage (const juce::MidiMessage&);

    // extra folders the user has added to the plugin scan
    const juce::Array<juce::File>& getExtraPluginPaths() const noexcept { return extraPluginPaths; }
    void addPluginSearchPath (const juce::File&);
    void removePluginSearchPath (int index);
    void savePluginSearchPaths();
    void loadPluginSearchPaths();
    void panic();

    // MIDI hardware output, used by MIDI Out nodes and CC feedback.
    // Several outputs can be active at once; every MIDI Out node broadcasts to all of them.
    void setMidiOutputDevice (const juce::String& identifier);      // exclusive helper
    void toggleMidiOutputDevice (const juce::String& identifier);
    bool isMidiOutputDeviceActive (const juce::String& identifier) const;
    juce::StringArray getMidiOutputDevices() const;
    void setMidiOutputDevices (const juce::StringArray& identifiers);
    juce::String getMidiOutputDevice() const;                      // first active output (legacy)
    void sendMidiOut (const juce::MidiMessage&);

    // metronome
    // metronome: several styles, one active at a time
    void setMetronomeOn (bool shouldClick) noexcept { metronomeOn.store (shouldClick); }
    bool isMetronomeOn() const noexcept { return metronomeOn.load(); }
    void setBpm (double newBpm) noexcept { bpm.store (juce::jlimit (30.0, 300.0, newBpm)); }
    double getBpm() const noexcept { return bpm.load(); }

    void setClickVolume (float volume) noexcept { clickVolume.store (volume); }
    float getClickVolume() const noexcept { return clickVolume.load(); }
    void setPatternVolume (float volume) noexcept { patternVolume.store (volume); }
    float getPatternVolume() const noexcept { return patternVolume.load(); }
    void setPatternEnabled (bool enabled) noexcept { patternEnabled.store (enabled); }
    bool isPatternEnabled() const noexcept { return patternEnabled.load(); }
    void setClickEveryNBeats (int beats) noexcept { clickEveryN.store (juce::jlimit (1, 8, beats)); }
    int getClickEveryNBeats() const noexcept { return clickEveryN.load(); }

    juce::StringArray getMetronomeStyles() const;
    juce::String getMetronomeStyle() const noexcept { return activeMetronomeStyle; }
    void setMetronomeStyle (const juce::String& name);
    bool addMetronomeStyle (const juce::String& name, const juce::File& clickWav,
                            const juce::File& patternWav, juce::String& error);
    bool deleteMetronomeStyle (const juce::String& name);
    bool isBuiltInMetronomeStyle (const juce::String& name) const;
    void loadMetronomeStyles();
    void saveMetronomeStyles();

    // Rhythm styles and built-in sample player (independent of external apps)
    void setRhythmStyle (std::shared_ptr<RhythmStyleData> style);
    void clearRhythmStyle();
    const RhythmStyleData* getRhythmStyle() const noexcept;
    void setRhythmPlaying (bool shouldPlay) noexcept;
    bool isRhythmPlaying() const noexcept;
    void requestRhythmSection (int sectionIndex, bool fillRequest) noexcept;
    int getRhythmCurrentSection() const noexcept;
    int getRhythmRequestedSection() const noexcept;
    void setRhythmPartGain (int part, float gain) noexcept;
    float getRhythmPartGain (int part) const noexcept;
    void setRhythmPartEnabled (int part, bool enabled) noexcept;
    bool isRhythmPartEnabled (int part) const noexcept;
    int getRhythmActiveVoices() const noexcept;
    int getRhythmTriggeredNotes() const noexcept;
    float getRhythmOutputPeak() const noexcept;
    bool loadRhythmKits();
    void unloadRhythmKits();
    bool areRhythmKitsLoaded() const noexcept;
    void requestRhythmStop() noexcept;
    bool isRhythmStopPending() const noexcept;
    void setRhythmReverbPreset (int index) noexcept;
    int getRhythmReverbPreset() const noexcept;
    void armRhythmSyncStart() noexcept;
    void disarmRhythmSyncStart() noexcept;
    bool isRhythmSyncStartArmed() const noexcept;

    // MIDI input shaping
    void setAutoEnableMidiInputs (bool shouldEnable) noexcept { autoEnableMidi.store (shouldEnable); }
    void setMidiChannelFilter (int channel) noexcept { midiChannelFilter.store (channel); }
    int getMidiChannelFilter() const noexcept { return midiChannelFilter.load(); }
    void setMidiTranspose (int semitones) noexcept { midiTranspose.store (semitones); }
    int getMidiTranspose() const noexcept { return midiTranspose.load(); }
    void setVelocityCurve (int curve) noexcept { velocityCurve.store (curve); }
    int getVelocityCurve() const noexcept { return velocityCurve.load(); }

    // Per-input settings (double-click a MIDI input in Wiring)
    struct MidiInputSettings
    {
        int transposeSemitones = 0;   // -24 .. +24
        int channelFilter = 0;        // 0 = all, 1..16
        bool blockNotes = false;
        bool blockCc = false;
        bool blockPitch = false;
        bool blockProgram = false;
        bool blockClock = false;
        bool blockSysex = false;
    };

    MidiInputSettings getMidiInputSettings (const juce::String& deviceId) const;
    void setMidiInputSettings (const juce::String& deviceId, const MidiInputSettings& settings);
    bool isMidiInputNoteActive (const juce::String& deviceId, int note) const;
    double getMidiInputLastActivityMs (const juce::String& deviceId) const;
    int getMidiInputLastNote (const juce::String& deviceId) const;
    juce::String getMidiInputLastText (const juce::String& deviceId) const;
    void panicMidiInput (const juce::String& deviceId);

    // Injecting a MIDI message from the phone link into the normal MIDI pipeline
    void injectMidiMessage (const juce::MidiMessage& message);

    // Live performance / monitor state for phone dock feedback
    std::bitset<128> getActiveMidiInputNotes() const;
    int getLastModWheel() const noexcept { return lastModWheel.load (std::memory_order_relaxed); }
    int getLastPitchBend() const noexcept { return lastPitchBend.load (std::memory_order_relaxed); }
    int getLastExpression() const noexcept { return lastExpression.load (std::memory_order_relaxed); }

    // MIDI learn: a hardware CC drives a plugin parameter
    bool beginCcLearn (int nodeId, int paramIndex);    void cancelCcLearn();
    bool isCcLearning() const noexcept { return ccLearning.load(); }
    int getParameterLearnNode() const noexcept { return parameterLearnNode.load(); }
    int findCcForParameter (int nodeId, int paramIndex, int& channel) const;
    void clearCcMapping (int nodeId, int paramIndex);
    void setCcMapping (int cc, int channel, int nodeId, int paramIndex);
    // a controller move that did not come from a MIDI device (phone over TCP)
    void injectCc (int channel, int cc, int value);
    int takeLearnedCc (int& channel);
    void clearAllCcMappings();
    juce::String describeCcMappings() const;

    // parameter learn: move a control in the plugin window and capture it
    bool beginParameterLearn (int nodeId);   // false if the node is not a plugin with parameters
    void cancelParameterLearn();
    bool isParameterLearning() const noexcept { return parameterLearnNode.load() >= 0; }
    int takeLearnedParameter();

    void pumpMidiEvents();
    const std::vector<juce::String>& getMidiMonitor() const noexcept { return midiMonitor; }

    void saveMidiMap();
    void loadMidiMap();

    juce::File getAppDir() const;
    juce::File getLogFile() const;
    juce::File getDeadMansPedalFile() const;

    // autosave: a rig snapshot written a couple of seconds after the last edit
    juce::File getAutosaveFile() const;
    void writeAutosaveIfDirty();
    void markCleanExit();
    bool lastExitWasCrash() const;

    void saveKnownPlugins();
    void loadKnownPlugins();

    std::function<void()> onGraphChanged;

private:
    struct Entry
    {
        int id = 0;
        std::unique_ptr<Node> node;
    };

    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData,
                                           int numInputChannels,
                                           float* const* outputChannelData,
                                           int numOutputChannels,
                                           int numSamples,
                                           const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override;
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;

    void processGraph (int numSamples);
    void rebuildOrder();
    bool wouldCreateCycle (int from, int to) const;
    void prepareAllNodes();
    void applyDeviceFormat (juce::AudioIODevice* device);
    juce::Point<int> defaultPositionForNewNode() const;
    juce::Colour colourForNode (int index) const;
    void notifyGraphChanged();
    void markSessionChanged() noexcept;
    juce::String initialiseAudioFallback();
    juce::String createAudioStateXml() const;
    void saveAudioState();
    void applyAudioStateXml (const juce::String& xmlText);

    std::vector<Entry> entries;
    std::vector<std::pair<int, int>> connections;
    std::vector<int> order;
    std::map<int, juce::Point<int>> positions;
    int nextId = 2;

    std::atomic<bool> dirty { false };
    std::atomic<bool> sessionDirty { false };
    bool crashedLastTime = false;
    double lastAutosaveMs = 0.0;

    struct MidiEvent
    {
        int type = 0; // 0 cc, 1 note on, 2 note off
        int channel = 1;
        int data1 = 0;
        int data2 = 0;
    };

    struct CcMapping
    {
        int cc = 0;
        int channel = 0;
        int nodeId = -1;
        int paramIndex = -1;
    };

    static constexpr int midiRingSize = 512;

    void pushMidiEvent (const juce::MidiMessage&);
    void applyCc (int cc, int channel, int value);
    bool isMappedController (int cc, int channel) const noexcept;
    void rebuildMappedCcMask() noexcept;

    std::array<MidiEvent, midiRingSize> midiRing;
    std::atomic<juce::uint32> midiWriteIndex { 0 };
    std::atomic<juce::uint32> midiReadIndex { 0 };

    std::vector<CcMapping> ccMappings;
    // Lock-free read copy of the learned CC map for the audio/MIDI threads.
    std::array<std::array<std::atomic<juce::uint64>, 2>, 17> mappedCcMask;
    std::vector<juce::String> midiMonitor;

    std::atomic<bool> ccLearning { false };
    std::atomic<bool> midiMapDirty { false };    std::atomic<int> ccLearnNode { -1 };
    std::atomic<int> ccLearnParam { -1 };
    std::atomic<int> learnedCc { -1 };
    std::atomic<int> learnedChannel { 0 };

    std::atomic<int> parameterLearnNode { -1 };
    std::atomic<int> learnedParameter { -1 };
    std::vector<float> parameterSnapshot;
    int parameterLearnCount = 0;
    int parameterLearnCandidate = -1;
    int parameterLearnStable = 0;

    std::atomic<int> midiChannelFilter { 0 };
    std::atomic<int> midiTranspose { 0 };
    std::atomic<bool> autoEnableMidi { true };
    std::atomic<int> velocityCurve { 0 };
    std::atomic<int> lastModWheel { -1 };
    std::atomic<int> lastPitchBend { 8192 };
    std::atomic<int> lastExpression { -1 };
    std::bitset<128> injectedActiveNotes;
    void recordPerformance (const juce::MidiMessage& message);

    struct MidiInputLive
    {
        std::bitset<128> activeNotes;
        std::bitset<128> notesEverSeen;
        double lastActivityMs = 0.0;
        int lastNote = -1;
        juce::String lastText;
    };

    mutable juce::SpinLock midiInputSettingsLock;
    std::map<juce::String, MidiInputSettings> midiInputSettings;
    std::map<juce::String, MidiInputLive> midiInputLive;
    void loadMidiInputSettings();
    void saveMidiInputSettings() const;

    std::atomic<float> masterGain { 1.0f };
    std::atomic<float> masterPeakL { 0.0f };
    std::atomic<float> masterPeakR { 0.0f };

    juce::CriticalSection midiOutLock;
    std::map<juce::String, std::unique_ptr<juce::MidiOutput>> midiOuts;
    std::atomic<double> lastMidiActivityMs { 0.0 };
    std::atomic<float> cpuUsage { 0.0f };
    std::atomic<bool> followExternalClock { false };
    std::atomic<bool> sendMidiClock { false };
    std::atomic<bool> clockExternal { false };
    std::atomic<double> clockLastTickMs { 0.0 };
    std::atomic<double> clockIntervalMs { 0.0 };
    std::atomic<int> countInBars { 0 };
    std::atomic<double> effectiveBpm { 120.0 };
    double countInBeatsLeft = 0.0;      // audio thread only
    double midiClockAccum = 0.0;        // audio thread only
    bool lastMetronomeOn = false;       // audio thread only
    juce::String audioError;
    juce::String pendingAudioStateXml;
    bool pendingMidiInputs = false;
    juce::StringArray pendingMidiInputIds;

    juce::AbstractFifo midiOutFifo { 2048 };
    std::array<juce::MidiMessage, 2048> midiOutMessages;

    juce::String lastLoadWarnings;

    std::atomic<bool> scanRunning { false };
    std::atomic<bool> shuttingDown { false };

    // reused by the audio thread so filtering does not allocate every block
    std::map<juce::String, juce::MidiBuffer> deviceMidiSnapshot;
    juce::MidiBuffer filterScratch;

    // per-device MIDI, filled on the MIDI thread and drained by the audio thread
    juce::SpinLock midiInLock;
    std::map<juce::String, juce::MidiBuffer> perDeviceMidi;

    juce::Array<juce::File> extraPluginPaths;

    std::atomic<bool> metronomeOn { false };
    std::atomic<double> bpm { 120.0 };

    std::atomic<float> clickVolume { 0.9f };
    std::atomic<float> patternVolume { 0.7f };
    std::atomic<bool> patternEnabled { true };
    std::atomic<int> clickEveryN { 2 };

    // one prepared engine per style swap; the audio thread only reads the pointer
    struct MetronomeStyleData
    {
        juce::String name;
        bool builtIn = true;
        std::vector<float> click;   // stereo interleaved, 48 kHz
        std::vector<float> bed;     // stereo interleaved, 48 kHz, one 4-beat bar
    };

    std::vector<MetronomeStyleData> metronomeStyles;
    juce::String activeMetronomeStyle { "Worship 50" };
    std::unique_ptr<MetronomeEngine> metronome;

    std::vector<std::shared_ptr<RhythmStyleData>> rhythmStylesOwned;
    std::atomic<const RhythmStyleData*> rhythmStylePointer { nullptr };
    std::unique_ptr<RhythmPlayer> rhythmPlayer;
    std::atomic<bool> rhythmSyncStartArmed { false };

    std::array<std::atomic<int>, numParts> partNode;
    std::array<std::atomic<int>, numParts> partChannel;

    juce::AudioDeviceManager devices;
    juce::MidiMessageCollector midiCollector;
    juce::MidiMessageCollector uiMidi;
    juce::MidiBuffer incomingMidi;
    juce::MidiBuffer shapedMidi;   // reused every block so the audio thread does not allocate
    juce::MidiBuffer uiMidiBuffer;
    juce::MidiKeyboardState keyboard;
    juce::AudioPluginFormatManager formatManager;
    juce::KnownPluginList known;

    juce::AudioBuffer<float> inputBuffer;
    juce::AudioBuffer<float> outputBuffer;
    juce::AudioBuffer<float> lastOutput;   // repeated while the graph is locked

    // written on the device thread, read from UI and message code
    std::atomic<double> sampleRate { 44100.0 };
    std::atomic<int> blockSize { 512 };

    juce::SpinLock graphLock;
    std::atomic<int> selectedNode { 0 };
    std::atomic<bool> audioRunning { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Engine)
};

} // namespace surface
