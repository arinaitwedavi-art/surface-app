#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace surface
{

class Node
{
public:
    Node (int nodeId, juce::String nodeName, juce::Colour nodeColour)
        : id (nodeId), name (std::move (nodeName)), colour (nodeColour)
    {
    }

    virtual ~Node() = default;

    int getId() const noexcept { return id; }
    const juce::String& getName() const noexcept { return name; }
    void setName (juce::String newName) { name = std::move (newName); }
    juce::Colour getColour() const noexcept { return colour; }

    virtual bool isInput() const { return false; }
    virtual bool isOutput() const { return false; }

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

    juce::AudioBuffer<float> buffer;
    juce::MidiBuffer midiBuffer;

protected:
    void setBufferSize (int channels, int samples)
    {
        buffer.setSize (channels, samples, false, true, true);
    }

private:
    int id;
    juce::String name;
    juce::Colour colour;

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
    bool removeNode (int nodeId);
    void renameNode (int nodeId, const juce::String& newName);
    void setNodeBypassed (int nodeId, bool shouldBypass);
    bool isNodeBypassed (int nodeId) const;
    int duplicateNode (int nodeId);
    bool connectNodes (int from, int to);
    void disconnectNodes (int from, int to);

    juce::Point<int> getNodePosition (int nodeId) const;
    void setNodePosition (int nodeId, juce::Point<int> position);

    float getMeter (int nodeId, int channel) const;
    int getSelectedNode() const noexcept { return selectedNode.load(); }
    void setSelectedNode (int nodeId) noexcept { selectedNode.store (nodeId); }

    double getCurrentSampleRate() const noexcept { return sampleRate; }
    int getCurrentBlockSize() const noexcept { return blockSize; }
    juce::String getAudioStatus() const;

    void saveSession (const juce::File&);
    bool loadSession (const juce::File&, juce::String& error);
    void newSession();

    void scanPlugins (std::function<void()> onFinished);
    void sendMidiMessage (const juce::MidiMessage&);

    juce::File getAppDir() const;
    juce::File getLogFile() const;
    juce::File getDeadMansPedalFile() const;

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
    juce::Point<int> defaultPositionForNewNode() const;
    juce::Colour colourForNode (int index) const;
    void notifyGraphChanged();

    std::vector<Entry> entries;
    std::vector<std::pair<int, int>> connections;
    std::vector<int> order;
    std::map<int, juce::Point<int>> positions;
    int nextId = 2;

    juce::AudioDeviceManager devices;
    juce::MidiMessageCollector midiCollector;
    juce::MidiMessageCollector uiMidi;
    juce::MidiBuffer incomingMidi;
    juce::MidiBuffer uiMidiBuffer;
    juce::MidiKeyboardState keyboard;
    juce::AudioPluginFormatManager formatManager;
    juce::KnownPluginList known;

    juce::AudioBuffer<float> inputBuffer;
    juce::AudioBuffer<float> outputBuffer;

    double sampleRate = 44100.0;
    int blockSize = 512;

    juce::SpinLock graphLock;
    std::atomic<int> selectedNode { 0 };
    std::atomic<bool> audioRunning { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Engine)
};

} // namespace surface
