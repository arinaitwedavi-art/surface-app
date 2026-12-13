#include "Engine.h"

#include <algorithm>

namespace surface
{

namespace
{
class PluginScanThread : public juce::ThreadWithProgressWindow
{
public:
    PluginScanThread (Engine& engineToScan, std::function<void()> finishedCallback)
        : juce::ThreadWithProgressWindow ("Scanning plugins", true, true),
          engine (engineToScan),
          finished (std::move (finishedCallback))
    {
    }

    void run() override
    {
        auto& formats = engine.formats();
        auto& known = engine.knownPlugins();

        const auto startTime = juce::Time::getMillisecondCounterHiRes();
        const int before = known.getNumTypes();

        for (int i = 0; i < formats.getNumFormats(); ++i)
        {
            auto* format = formats.getFormat (i);
            if (format == nullptr || ! format->canScanForPlugins())
                continue;

            juce::PluginDirectoryScanner scanner (known, *format,
                                                 format->getDefaultLocationsToSearch(),
                                                 true, engine.getDeadMansPedalFile());
            juce::String name;
            while (! threadShouldExit() && scanner.scanNextFile (true, name))
            {
                setStatusMessage ("Scanning " + name);
                setProgress (scanner.getProgress());
            }

            if (threadShouldExit())
                break;
        }

        const auto elapsed = juce::Time::getMillisecondCounterHiRes() - startTime;
        juce::Logger::writeToLog ("[surface] scan finished in " + juce::String (elapsed, 0)
                                  + " ms, " + juce::String (known.getNumTypes() - before)
                                  + " new of " + juce::String (known.getNumTypes()) + " devices");
    }

    void threadComplete (bool) override
    {
        if (finished)
            finished();
        delete this;
    }

private:
    Engine& engine;
    std::function<void()> finished;
};
} // namespace

//==============================================================================
void Node::updatePeak (const juce::AudioBuffer<float>& audio, int numSamples) noexcept
{
    const auto readPeak = [&audio, numSamples] (int channel) -> float
    {
        if (channel >= audio.getNumChannels() || numSamples <= 0)
            return 0.0f;
        return audio.getMagnitude (channel, 0, numSamples);
    };

    const auto decay = [] (std::atomic<float>& value, float incoming)
    {
        value.store (juce::jmax (incoming, value.load (std::memory_order_relaxed) * 0.97f),
                     std::memory_order_relaxed);
    };

    decay (peakL, readPeak (0));
    decay (peakR, readPeak (1));
}

float Node::getPeak (int channel) const noexcept
{
    return channel == 0 ? peakL.load (std::memory_order_relaxed)
                        : peakR.load (std::memory_order_relaxed);
}

//==============================================================================
PluginNode::PluginNode (int nodeId, std::unique_ptr<juce::AudioPluginInstance> instance, juce::Colour nodeColour)
    : Node (nodeId, instance != nullptr ? instance->getName() : juce::String ("Plugin"), nodeColour),
      plugin (std::move (instance))
{
    if (plugin != nullptr)
        midiBuffer.ensureSize (2048);
}

juce::PluginDescription PluginNode::getDescription() const
{
    return plugin != nullptr ? plugin->getPluginDescription() : juce::PluginDescription();
}

juce::String PluginNode::getFormatName() const
{
    return plugin != nullptr ? plugin->getPluginDescription().pluginFormatName : juce::String();
}

bool PluginNode::isInstrument() const
{
    return plugin != nullptr && plugin->getPluginDescription().isInstrument;
}

void PluginNode::prepare (double sampleRate, int blockSize)
{
    setBufferSize (2, blockSize);
    midiBuffer.ensureSize (2048);

    if (plugin == nullptr)
        return;

    plugin->setRateAndBufferSizeDetails (sampleRate, blockSize);
    plugin->prepareToPlay (sampleRate, blockSize);

    const int channels = juce::jmax (2, juce::jmax (plugin->getTotalNumInputChannels(),
                                                    plugin->getTotalNumOutputChannels()));
    adapter.setSize (channels, blockSize, false, true, true);
}

void PluginNode::process (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    if (plugin == nullptr)
        return;

    const int numSamples = audio.getNumSamples();
    if (adapter.getNumSamples() < numSamples)
        return;

    adapter.clear();
    const int channelsIn = juce::jmin (adapter.getNumChannels(), audio.getNumChannels());
    for (int ch = 0; ch < channelsIn; ++ch)
        adapter.copyFrom (ch, 0, audio, ch, 0, numSamples);

    plugin->processBlock (adapter, midi);

    audio.clear();
    const int channelsOut = juce::jmin (audio.getNumChannels(), adapter.getNumChannels());
    for (int ch = 0; ch < channelsOut; ++ch)
        audio.copyFrom (ch, 0, adapter, ch, 0, numSamples);
}

void PluginNode::reset()
{
    if (plugin != nullptr)
        plugin->reset();
}

juce::AudioProcessorParameter* PluginNode::getParameter (int index) const
{
    if (plugin == nullptr)
        return nullptr;

    const auto& parameters = plugin->getParameters();
    return juce::isPositiveAndBelow (index, parameters.size()) ? parameters[index] : nullptr;
}

int PluginNode::getNumParameters() const
{
    return plugin != nullptr ? juce::jmin (8, plugin->getParameters().size()) : 0;
}

juce::String PluginNode::getParameterName (int index) const
{
    if (auto* parameter = getParameter (index))
        return parameter->getName (32).trim();

    return {};
}

float PluginNode::getParameterValue (int index) const
{
    if (auto* parameter = getParameter (index))
        return parameter->getValue();

    return 0.0f;
}

void PluginNode::setParameterValue (int index, float value)
{
    if (auto* parameter = getParameter (index))
        parameter->setValue (juce::jlimit (0.0f, 1.0f, value));
}

//==============================================================================
Engine::Engine()
{
    positions[0] = { 40, 140 };
    positions[1] = { 548, 140 };

    entries.push_back ({ 0, std::make_unique<InputNode> (0) });
    entries.push_back ({ 1, std::make_unique<OutputNode> (1) });
    rebuildOrder();

    juce::addDefaultFormatsToManager (formatManager);
    getAppDir().createDirectory();
    loadKnownPlugins();
}

Engine::~Engine()
{
    stopAudio();
}

void Engine::startAudio()
{
    if (audioRunning.exchange (true))
        return;

    juce::Logger::writeToLog ("[surface] opening audio device");
    const auto error = devices.initialiseWithDefaultDevices (0, 2);
    if (error.isNotEmpty())
        juce::Logger::writeToLog ("[surface] audio init error: " + error);

    const auto midiDevices = juce::MidiInput::getAvailableDevices();
    for (const auto& device : midiDevices)
        devices.setMidiInputDeviceEnabled (device.identifier, true);

    devices.addMidiInputDeviceCallback (juce::String(), this);
    juce::Logger::writeToLog ("[surface] MIDI inputs: " + juce::String (midiDevices.size()));

    if (auto* device = devices.getCurrentAudioDevice())
    {
        sampleRate = device->getCurrentSampleRate();
        blockSize = device->getCurrentBufferSizeSamples();
        juce::Logger::writeToLog ("[surface] device " + device->getName()
                                  + " " + juce::String (sampleRate) + " Hz / "
                                  + juce::String (blockSize) + " samples");
    }
    else
    {
        juce::Logger::writeToLog ("[surface] no audio device opened");
    }

    devices.addAudioCallback (this);
    juce::Logger::writeToLog ("[surface] audio callback attached");
}

void Engine::stopAudio()
{
    audioRunning.store (false);
    devices.removeAudioCallback (this);
    devices.removeMidiInputDeviceCallback (juce::String(), this);
    devices.closeAudioDevice();
}

void Engine::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    sampleRate = device != nullptr ? device->getCurrentSampleRate() : 44100.0;
    blockSize = device != nullptr ? device->getCurrentBufferSizeSamples() : 512;
    if (blockSize <= 0)
        blockSize = 512;

    midiCollector.reset (sampleRate);
    uiMidi.reset (sampleRate);
    keyboard.reset();

    inputBuffer.setSize (2, blockSize, false, true, true);
    outputBuffer.setSize (2, blockSize, false, true, true);

    prepareAllNodes();

    juce::Logger::writeToLog ("[surface] prepared " + juce::String ((int) entries.size())
                              + " nodes at " + juce::String (sampleRate) + " Hz / "
                              + juce::String (blockSize) + " samples");
}

void Engine::prepareAllNodes()
{
    const juce::SpinLock::ScopedLockType lock (graphLock);
    for (auto& entry : entries)
        if (entry.node != nullptr)
            entry.node->prepare (sampleRate, blockSize);

    rebuildOrder();
}

void Engine::audioDeviceStopped()
{
    juce::Logger::writeToLog ("[surface] audio device stopped");
}

void Engine::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& message)
{
    midiCollector.addMessageToQueue (message);
}

void Engine::sendMidiMessage (const juce::MidiMessage& message)
{
    uiMidi.addMessageToQueue (message);
}

void Engine::audioDeviceIOCallbackWithContext (const float* const* inputChannelData,
                                               int numInputChannels,
                                               float* const* outputChannelData,
                                               int numOutputChannels,
                                               int numSamples,
                                               const juce::AudioIODeviceCallbackContext&)
{
    for (int ch = 0; ch < numOutputChannels; ++ch)
        if (outputChannelData[ch] != nullptr)
            juce::FloatVectorOperations::clear (outputChannelData[ch], numSamples);

    const juce::SpinLock::ScopedTryLockType lock (graphLock);
    if (! lock.isLocked())
        return;

    if (numSamples <= 0 || inputBuffer.getNumSamples() < numSamples || outputBuffer.getNumSamples() < numSamples)
        return;

    incomingMidi.clear();
    midiCollector.removeNextBlockOfMessages (incomingMidi, numSamples);

    uiMidiBuffer.clear();
    uiMidi.removeNextBlockOfMessages (uiMidiBuffer, numSamples);
    incomingMidi.addEvents (uiMidiBuffer, 0, -1, 0);

    inputBuffer.clear();
    for (int ch = 0; ch < juce::jmin (2, numInputChannels); ++ch)
        if (inputChannelData[ch] != nullptr)
            inputBuffer.copyFrom (ch, 0, inputChannelData[ch], numSamples);

    outputBuffer.clear();
    processGraph (numSamples);

    for (int ch = 0; ch < juce::jmin (2, numOutputChannels); ++ch)
        if (outputChannelData[ch] != nullptr)
            juce::FloatVectorOperations::copy (outputChannelData[ch],
                                               outputBuffer.getReadPointer (ch),
                                               numSamples);
}

void Engine::processGraph (int numSamples)
{
    for (int nodeId : order)
    {
        auto* node = findNode (nodeId);
        if (node == nullptr)
            continue;

        node->buffer.clear (0, numSamples);
        node->midiBuffer.clear();

        if (node->isInput())
        {
            const int channels = juce::jmin (2, inputBuffer.getNumChannels());
            for (int ch = 0; ch < channels; ++ch)
                node->buffer.copyFrom (ch, 0, inputBuffer, ch, 0, numSamples);

            node->midiBuffer.addEvents (incomingMidi, 0, -1, 0);
            keyboard.processNextMidiBuffer (node->midiBuffer, 0, numSamples, true);
        }
        else
        {
            for (const auto& connection : connections)
            {
                if (connection.second != nodeId)
                    continue;

                auto* source = findNode (connection.first);
                if (source == nullptr)
                    continue;

                const int channels = juce::jmin (2, juce::jmin (source->buffer.getNumChannels(),
                                                                node->buffer.getNumChannels()));
                for (int ch = 0; ch < channels; ++ch)
                    node->buffer.addFrom (ch, 0, source->buffer, ch, 0, numSamples);

                node->midiBuffer.addEvents (source->midiBuffer, 0, -1, 0);
            }
        }

        if (node->isOutput())
        {
            const int channels = juce::jmin (2, outputBuffer.getNumChannels());
            for (int ch = 0; ch < channels; ++ch)
                outputBuffer.addFrom (ch, 0, node->buffer, ch, 0, numSamples);
        }
        else
        {
            if (! node->bypassed.load (std::memory_order_relaxed))
                node->process (node->buffer, node->midiBuffer);
        }

        node->updatePeak (node->buffer, numSamples);
        node->buffer.applyGain (node->gain.load (std::memory_order_relaxed));
    }
}

void Engine::rebuildOrder()
{
    order.clear();

    std::map<int, int> indegree;
    std::map<int, std::vector<int>> adjacency;

    for (const auto& entry : entries)
        indegree[entry.id] = 0;

    for (const auto& connection : connections)
    {
        if (indegree.count (connection.first) == 0 || indegree.count (connection.second) == 0)
            continue;

        adjacency[connection.first].push_back (connection.second);
        ++indegree[connection.second];
    }

    std::vector<int> queue;
    for (const auto& item : indegree)
        if (item.second == 0)
            queue.push_back (item.first);

    std::sort (queue.begin(), queue.end());

    while (! queue.empty())
    {
        const int current = queue.front();
        queue.erase (queue.begin());
        order.push_back (current);

        for (int next : adjacency[current])
        {
            if (--indegree[next] == 0)
                queue.push_back (next);
        }
    }

    for (const auto& entry : entries)
        if (std::find (order.begin(), order.end(), entry.id) == order.end())
            order.push_back (entry.id);
}

bool Engine::wouldCreateCycle (int from, int to) const
{
    if (from == to)
        return true;

    std::vector<int> stack { to };
    while (! stack.empty())
    {
        const int current = stack.back();
        stack.pop_back();

        if (current == from)
            return true;

        for (const auto& connection : connections)
            if (connection.first == current)
                stack.push_back (connection.second);
    }

    return false;
}

std::vector<Node*> Engine::getNodes() const
{
    std::vector<Node*> result;
    result.reserve (entries.size());
    for (const auto& entry : entries)
        if (entry.node != nullptr)
            result.push_back (entry.node.get());

    return result;
}

Node* Engine::findNode (int nodeId) const
{
    for (const auto& entry : entries)
        if (entry.id == nodeId)
            return entry.node.get();

    return nullptr;
}

int Engine::addPlugin (const juce::PluginDescription& description, juce::String& error)
{
    juce::Logger::writeToLog ("[surface] loading plugin " + description.name + " (" + description.pluginFormatName + ")");

    auto instance = formatManager.createPluginInstance (description, sampleRate, blockSize, error);
    if (instance == nullptr)
    {
        juce::Logger::writeToLog ("[surface] plugin load failed: " + error);
        return -1;
    }

    const int id = nextId;
    auto node = std::make_unique<PluginNode> (id, std::move (instance), colourForNode (id));
    node->prepare (sampleRate, blockSize);

    {
        const juce::SpinLock::ScopedLockType lock (graphLock);
        positions[id] = defaultPositionForNewNode();
        entries.push_back ({ id, std::move (node) });
        ++nextId;
        rebuildOrder();
    }

    juce::Logger::writeToLog ("[surface] added plugin node " + juce::String (id));

    // the first instrument is wired up so the keyboard makes sound straight away
    if (entries.size() == 3)
    {
        if (auto* added = dynamic_cast<PluginNode*> (findNode (id)))
        {
            if (added->isInstrument())
            {
                connectNodes (0, id);
                connectNodes (id, 1);
            }
        }
    }

    notifyGraphChanged();
    return id;
}

void Engine::renameNode (int nodeId, const juce::String& newName)
{
    const auto trimmed = newName.trim();

    if (trimmed.isEmpty())
        return;

    if (auto* node = findNode (nodeId))
    {
        node->setName (trimmed);
        juce::Logger::writeToLog ("[surface] renamed node " + juce::String (nodeId) + " to " + trimmed);
        notifyGraphChanged();
    }
}

void Engine::setNodeBypassed (int nodeId, bool shouldBypass)
{
    if (auto* node = findNode (nodeId))
    {
        node->bypassed.store (shouldBypass, std::memory_order_relaxed);
        notifyGraphChanged();
    }
}

bool Engine::isNodeBypassed (int nodeId) const
{
    if (auto* node = findNode (nodeId))
        return node->bypassed.load (std::memory_order_relaxed);

    return false;
}

int Engine::duplicateNode (int nodeId)
{
    auto* source = dynamic_cast<PluginNode*> (findNode (nodeId));

    if (source == nullptr || source->getInstance() == nullptr)
        return -1;

    juce::String error;
    auto instance = formatManager.createPluginInstance (source->getDescription(),
                                                        sampleRate, blockSize, error);

    if (instance == nullptr)
    {
        juce::Logger::writeToLog ("[surface] duplicate failed: " + error);
        return -1;
    }

    juce::MemoryBlock state;
    source->getInstance()->getStateInformation (state);

    if (state.getSize() > 0)
        instance->setStateInformation (state.getData(), (int) state.getSize());

    const int id = nextId;

    auto copy = std::make_unique<PluginNode> (id, std::move (instance), source->getColour());
    copy->prepare (sampleRate, blockSize);
    copy->gain.store (source->gain.load (std::memory_order_relaxed));
    copy->bypassed.store (source->bypassed.load (std::memory_order_relaxed));
    copy->setName (source->getName() + " copy");

    {
        const juce::SpinLock::ScopedLockType lock (graphLock);

        const auto position = positions.count (nodeId) > 0 ? positions[nodeId]
                                                           : juce::Point<int> (300, 140);
        positions[id] = position.translated (26, 26);
        entries.push_back ({ id, std::move (copy) });

        std::vector<std::pair<int, int>> added;

        for (const auto& connection : connections)
        {
            if (connection.first == nodeId)
                added.push_back ({ id, connection.second });
            else if (connection.second == nodeId)
                added.push_back ({ connection.first, id });
        }

        connections.insert (connections.end(), added.begin(), added.end());
        ++nextId;
        rebuildOrder();
    }

    juce::Logger::writeToLog ("[surface] duplicated node " + juce::String (nodeId)
                              + " as " + juce::String (id));
    notifyGraphChanged();
    return id;
}

bool Engine::removeNode (int nodeId)
{
    if (nodeId < 2)
        return false;

    std::unique_ptr<Node> doomed;
    {
        const juce::SpinLock::ScopedLockType lock (graphLock);

        auto it = std::find_if (entries.begin(), entries.end(),
                                [nodeId] (const Entry& entry) { return entry.id == nodeId; });
        if (it == entries.end())
            return false;

        doomed = std::move (it->node);
        entries.erase (it);

        connections.erase (std::remove_if (connections.begin(), connections.end(),
                                           [nodeId] (const std::pair<int, int>& connection)
                                           {
                                               return connection.first == nodeId || connection.second == nodeId;
                                           }),
                           connections.end());

        positions.erase (nodeId);
        rebuildOrder();
    }

    doomed.reset();
    if (selectedNode.load() == nodeId)
        selectedNode.store (0);

    notifyGraphChanged();
    return true;
}

bool Engine::connectNodes (int from, int to)
{
    if (from == to)
        return false;

    if (findNode (from) == nullptr || findNode (to) == nullptr)
        return false;

    if (from == 1 || to == 0)
        return false;

    for (const auto& connection : connections)
        if (connection.first == from && connection.second == to)
            return false;

    if (wouldCreateCycle (from, to))
        return false;

    {
        const juce::SpinLock::ScopedLockType lock (graphLock);
        connections.push_back ({ from, to });
        rebuildOrder();
    }

    notifyGraphChanged();
    return true;
}

void Engine::disconnectNodes (int from, int to)
{
    bool changed = false;
    {
        const juce::SpinLock::ScopedLockType lock (graphLock);
        const auto before = connections.size();
        connections.erase (std::remove (connections.begin(), connections.end(), std::make_pair (from, to)),
                           connections.end());
        changed = connections.size() != before;
        if (changed)
            rebuildOrder();
    }

    if (changed)
        notifyGraphChanged();
}

juce::Point<int> Engine::getNodePosition (int nodeId) const
{
    const auto it = positions.find (nodeId);
    return it != positions.end() ? it->second : juce::Point<int>();
}

void Engine::setNodePosition (int nodeId, juce::Point<int> position)
{
    positions[nodeId] = position;
}

float Engine::getMeter (int nodeId, int channel) const
{
    if (auto* node = findNode (nodeId))
        return node->getPeak (channel);

    return 0.0f;
}

juce::Point<int> Engine::defaultPositionForNewNode() const
{
    const int count = (int) entries.size();
    return { 300 + (count % 3) * 40, 120 + (count / 3) * 40 };
}

juce::Colour Engine::colourForNode (int index) const
{
    static const juce::Colour palette[] = {
        juce::Colour (0xff2dd4bf),
        juce::Colour (0xff8ab4f8),
        juce::Colour (0xfff0a35e),
        juce::Colour (0xffc792ea),
        juce::Colour (0xff7bd88f)
    };

    return palette[index % (int) (sizeof (palette) / sizeof (palette[0]))];
}

void Engine::notifyGraphChanged()
{
    if (onGraphChanged)
        onGraphChanged();
}

//==============================================================================
void Engine::saveSession (const juce::File& file)
{
    struct SavedNode
    {
        int id;
        juce::Point<int> position;
        juce::String description;
        juce::String state;
    };

    std::vector<SavedNode> savedNodes;
    std::vector<std::pair<int, int>> savedConnections;

    {
        const juce::SpinLock::ScopedLockType lock (graphLock);

        for (const auto& entry : entries)
        {
            auto* pluginNode = dynamic_cast<PluginNode*> (entry.node.get());
            if (pluginNode == nullptr || pluginNode->getInstance() == nullptr)
                continue;

            SavedNode saved;
            saved.id = entry.id;
            const auto position = positions.find (entry.id);
            saved.position = position != positions.end() ? position->second : juce::Point<int>();

            if (auto descriptionXml = pluginNode->getDescription().createXml())
                saved.description = descriptionXml->toString (juce::XmlElement::TextFormat().singleLine());

            juce::MemoryBlock state;
            pluginNode->getInstance()->getStateInformation (state);
            saved.state = state.toBase64Encoding();

            savedNodes.push_back (std::move (saved));
        }

        savedConnections = connections;
    }

    juce::ValueTree tree ("SurfaceSession");
    tree.setProperty ("version", 1, nullptr);

    for (const auto& saved : savedNodes)
    {
        juce::ValueTree nodeTree ("Node");
        nodeTree.setProperty ("id", saved.id, nullptr);
        nodeTree.setProperty ("x", saved.position.x, nullptr);
        nodeTree.setProperty ("y", saved.position.y, nullptr);
        nodeTree.setProperty ("description", saved.description, nullptr);
        nodeTree.setProperty ("state", saved.state, nullptr);
        tree.appendChild (nodeTree, nullptr);
    }

    for (const auto& connection : savedConnections)
    {
        juce::ValueTree connectionTree ("Connection");
        connectionTree.setProperty ("from", connection.first, nullptr);
        connectionTree.setProperty ("to", connection.second, nullptr);
        tree.appendChild (connectionTree, nullptr);
    }

    if (auto xml = tree.createXml())
        xml->writeTo (file);

    juce::Logger::writeToLog ("[surface] saved session to " + file.getFullPathName());
}

bool Engine::loadSession (const juce::File& file, juce::String& error)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr)
    {
        error = "Could not read " + file.getFileName();
        return false;
    }

    if (! xml->hasTagName ("SurfaceSession"))
    {
        error = file.getFileName() + " is not a Surface session";
        return false;
    }

    newSession();

    std::vector<std::pair<int, int>> savedConnections;
    int highestId = 1;

    for (int i = 0; i < xml->getNumChildElements(); ++i)
    {
        auto* child = xml->getChildElement (i);
        if (child == nullptr)
            continue;

        if (child->hasTagName ("Node"))
        {
            auto descriptionXml = juce::XmlDocument::parse (child->getStringAttribute ("description"));
            if (descriptionXml == nullptr)
                continue;

            juce::PluginDescription description;
            if (! description.loadFromXml (*descriptionXml))
                continue;

            juce::String loadError;
            auto instance = formatManager.createPluginInstance (description, sampleRate, blockSize, loadError);
            if (instance == nullptr)
            {
                juce::Logger::writeToLog ("[surface] session plugin failed: " + loadError);
                continue;
            }

            juce::MemoryBlock state;
            state.fromBase64Encoding (child->getStringAttribute ("state"));
            if (state.getSize() > 0)
                instance->setStateInformation (state.getData(), (int) state.getSize());

            const int id = child->getIntAttribute ("id", nextId);
            highestId = juce::jmax (highestId, id);

            auto node = std::make_unique<PluginNode> (id, std::move (instance), colourForNode (id));
            node->prepare (sampleRate, blockSize);

            {
                const juce::SpinLock::ScopedLockType lock (graphLock);
                positions[id] = { child->getIntAttribute ("x", 300),
                                  child->getIntAttribute ("y", 150) };
                entries.push_back ({ id, std::move (node) });
            }
        }
        else if (child->hasTagName ("Connection"))
        {
            savedConnections.push_back ({ child->getIntAttribute ("from", -1),
                                          child->getIntAttribute ("to", -1) });
        }
    }

    {
        const juce::SpinLock::ScopedLockType lock (graphLock);
        connections = savedConnections;
        nextId = highestId + 1;
        rebuildOrder();
    }

    notifyGraphChanged();
    juce::Logger::writeToLog ("[surface] loaded session " + file.getFullPathName());
    return true;
}

void Engine::newSession()
{
    std::vector<std::unique_ptr<Node>> doomed;

    {
        const juce::SpinLock::ScopedLockType lock (graphLock);

        for (auto& entry : entries)
            if (entry.id >= 2)
                doomed.push_back (std::move (entry.node));

        entries.erase (std::remove_if (entries.begin(), entries.end(),
                                       [] (const Entry& entry) { return entry.node == nullptr; }),
                       entries.end());

        connections.clear();
        positions.clear();
        positions[0] = { 40, 140 };
        positions[1] = { 548, 140 };
        nextId = 2;
        rebuildOrder();
    }

    doomed.clear();
    selectedNode.store (0);
    notifyGraphChanged();
}

//==============================================================================
void Engine::scanPlugins (std::function<void()> onFinished)
{
    auto thread = new PluginScanThread (*this, [this, finished = std::move (onFinished)]() mutable
    {
        saveKnownPlugins();
        if (finished)
            finished();
    });
    thread->launchThread();
}

juce::File Engine::getAppDir() const
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("Surface");
    dir.createDirectory();
    return dir;
}

juce::File Engine::getLogFile() const
{
    return getAppDir().getChildFile ("surface.log");
}

juce::File Engine::getDeadMansPedalFile() const
{
    return getAppDir().getChildFile ("scan-crash.txt");
}

void Engine::saveKnownPlugins()
{
    if (auto xml = known.createXml())
        xml->writeTo (getAppDir().getChildFile ("plugins.xml"));
}

void Engine::loadKnownPlugins()
{
    const auto file = getAppDir().getChildFile ("plugins.xml");
    if (! file.existsAsFile())
        return;

    if (auto xml = juce::XmlDocument::parse (file))
        known.recreateFromXml (*xml);
}

juce::String Engine::getAudioStatus() const
{
    if (auto* device = devices.getCurrentAudioDevice())
        return device->getName() + "   "
               + juce::String (device->getCurrentSampleRate() / 1000.0, 1) + " kHz   "
               + juce::String (device->getCurrentBufferSizeSamples()) + " smp";

    return "No audio device";
}

} // namespace surface
