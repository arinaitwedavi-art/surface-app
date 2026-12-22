#include "Engine.h"

#include "../assets/metronome/click_sample.h"
#include "../assets/metronome/pattern_bed.h"

#include <algorithm>
#include <cmath>

namespace surface
{

namespace
{
class PluginScanThread : public juce::ThreadWithProgressWindow
{
public:
    PluginScanThread (Engine& engineToScan, juce::Array<juce::File> extraPaths,
                      std::function<void()> finishedCallback)
        : juce::ThreadWithProgressWindow ("Scanning plugins", true, true),
          engine (engineToScan),
          extraPluginPaths (std::move (extraPaths)),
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
            if (engine.isShuttingDown())
                break;

            auto* format = formats.getFormat (i);
            if (format == nullptr || ! format->canScanForPlugins())
                continue;

            auto searchPaths = format->getDefaultLocationsToSearch();

            for (const auto& folder : extraPluginPaths)
                searchPaths.addIfNotAlreadyThere (folder);

            juce::PluginDirectoryScanner scanner (known, *format, searchPaths,
                                                 true, engine.getDeadMansPedalFile());
            juce::String name;
            while (! threadShouldExit() && ! engine.isShuttingDown()
                   && scanner.scanNextFile (true, name))
            {
                setStatusMessage ("Scanning " + name);
                setProgress (scanner.getProgress());
            }

            if (threadShouldExit() || engine.isShuttingDown())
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
    juce::Array<juce::File> extraPluginPaths;
    std::function<void()> finished;
};

// Pedals (sustain/portamento/sostenuto/soft/legato/hold 2) and channel-mode
// messages must not be captured by MIDI learn: a sustain press while Learn is
// armed should keep Learn waiting for a real fader/knob/controller.
bool isCcLearnable (int cc) noexcept
{
    return ! ((cc >= 64 && cc <= 69) || (cc >= 120 && cc <= 127));
}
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
    midiBuffer.ensureSize (8192);

    if (plugin == nullptr)
        return;

    // Some VST3 instruments only fully reset their DSP clocks/tuning when
    // resources are released before they are prepared at a new format.
    plugin->releaseResources();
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

    adapter.clear (0, numSamples);
    const int channelsIn = juce::jmin (adapter.getNumChannels(), audio.getNumChannels());
    for (int ch = 0; ch < channelsIn; ++ch)
        adapter.copyFrom (ch, 0, audio, ch, 0, numSamples);

    plugin->processBlock (adapter, midi);

    audio.clear (0, numSamples);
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
    return plugin != nullptr ? plugin->getParameters().size() : 0;
}

int PluginNode::getParameterCount() const
{
    return plugin != nullptr ? plugin->getParameters().size() : 0;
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
        parameter->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, value));
}

//==============================================================================
Engine::Engine()
{
    positions[0] = { 40, 140 };
    positions[1] = { 548, 140 };

    entries.push_back ({ 0, std::make_unique<InputNode> (0) });
    entries.push_back ({ 1, std::make_unique<OutputNode> (1) });
    rebuildOrder();

    for (int i = 0; i < numParts; ++i)
    {
        partNode[(size_t) i].store (-1, std::memory_order_relaxed);
        partChannel[(size_t) i].store (0, std::memory_order_relaxed);
    }

    juce::addDefaultFormatsToManager (formatManager);
    getAppDir().createDirectory();

    const auto cleanExitMarker = getAppDir().getChildFile ("clean-exit.txt");
    crashedLastTime = ! cleanExitMarker.existsAsFile();
    cleanExitMarker.deleteFile();

    for (auto& channelMask : mappedCcMask)
        for (auto& word : channelMask)
            word.store (0, std::memory_order_relaxed);

    rhythmPlayer = std::make_unique<RhythmPlayer>();

    loadKnownPlugins();
    loadPluginSearchPaths();
    loadMidiMap();
    loadMidiInputSettings();
    loadMetronomeStyles();
    setMetronomeStyle (activeMetronomeStyle);
}

void Engine::setRhythmStyle (std::shared_ptr<RhythmStyleData> style)
{
    if (style == nullptr)
    {
        clearRhythmStyle();
        return;
    }

    rhythmStylesOwned.push_back (std::move (style));
    const auto* raw = rhythmStylesOwned.back().get();
    rhythmStylePointer.store (raw, std::memory_order_release);

    if (rhythmPlayer != nullptr)
        rhythmPlayer->setStyle (raw);
}

void Engine::clearRhythmStyle()
{
    rhythmStylePointer.store (nullptr, std::memory_order_release);
    if (rhythmPlayer != nullptr)
        rhythmPlayer->setStyle (nullptr);
}

const RhythmStyleData* Engine::getRhythmStyle() const noexcept
{
    return rhythmStylePointer.load (std::memory_order_acquire);
}

void Engine::setRhythmPlaying (bool shouldPlay) noexcept
{
    if (rhythmPlayer != nullptr)
        rhythmPlayer->setPlaying (shouldPlay);
}

bool Engine::isRhythmPlaying() const noexcept
{
    return rhythmPlayer != nullptr && rhythmPlayer->isPlaying();
}

void Engine::requestRhythmSection (int sectionIndex, bool fillRequest) noexcept
{
    if (rhythmPlayer != nullptr)
        rhythmPlayer->requestSection (sectionIndex, fillRequest);
}

int Engine::getRhythmCurrentSection() const noexcept
{
    return rhythmPlayer != nullptr ? rhythmPlayer->getCurrentSection() : -1;
}

int Engine::getRhythmRequestedSection() const noexcept
{
    return rhythmPlayer != nullptr ? rhythmPlayer->getRequestedSection() : -1;
}

void Engine::setRhythmPartGain (int part, float gain) noexcept
{
    if (rhythmPlayer != nullptr)
        rhythmPlayer->setPartGain (part, gain);
}

float Engine::getRhythmPartGain (int part) const noexcept
{
    return rhythmPlayer != nullptr ? rhythmPlayer->getPartGain (part) : 1.0f;
}

void Engine::setRhythmPartEnabled (int part, bool enabled) noexcept
{
    if (rhythmPlayer != nullptr)
        rhythmPlayer->setPartEnabled (part, enabled);
}

bool Engine::isRhythmPartEnabled (int part) const noexcept
{
    return rhythmPlayer != nullptr && rhythmPlayer->isPartEnabled (part);
}

int Engine::getRhythmActiveVoices() const noexcept
{
    return rhythmPlayer != nullptr ? rhythmPlayer->getActiveVoiceCount() : 0;
}

int Engine::getRhythmTriggeredNotes() const noexcept
{
    return rhythmPlayer != nullptr ? rhythmPlayer->getTriggeredNoteCount() : 0;
}

float Engine::getRhythmOutputPeak() const noexcept
{
    return rhythmPlayer != nullptr ? rhythmPlayer->getOutputPeak() : 0.0f;
}

bool Engine::loadRhythmKits()
{
    if (rhythmPlayer == nullptr)
        return false;

    if (rhythmPlayer->isKitLoaded())
        return true;

    auto newKit = RhythmPlayer::createLoadedKit();

    if (newKit == nullptr)
        return false;

    std::unique_ptr<RhythmPlayer::Kit> oldKit;

    {
        const juce::SpinLock::ScopedLockType lock (graphLock);
        oldKit = rhythmPlayer->replaceKit (std::move (newKit));
    }

    // oldKit is freed here, outside the graph lock and off the audio thread.
    return rhythmPlayer->isKitLoaded();
}

void Engine::unloadRhythmKits()
{
    if (rhythmPlayer == nullptr)
        return;

    std::unique_ptr<RhythmPlayer::Kit> oldKit;

    {
        const juce::SpinLock::ScopedLockType lock (graphLock);
        rhythmPlayer->setPlaying (false);
        oldKit = rhythmPlayer->replaceKit (nullptr);
    }

    juce::Logger::writeToLog ("[surface] rhythm kit unloaded");
}

bool Engine::areRhythmKitsLoaded() const noexcept
{
    return rhythmPlayer != nullptr && rhythmPlayer->isKitLoaded();
}

void Engine::requestRhythmStop() noexcept
{
    if (rhythmPlayer != nullptr)
        rhythmPlayer->requestStop();
}

bool Engine::isRhythmStopPending() const noexcept
{
    return rhythmPlayer != nullptr && rhythmPlayer->isStopPending();
}

void Engine::setRhythmReverbPreset (int index) noexcept
{
    if (rhythmPlayer != nullptr)
        rhythmPlayer->setReverbPreset (index);
}

int Engine::getRhythmReverbPreset() const noexcept
{
    return rhythmPlayer != nullptr ? rhythmPlayer->getReverbPreset() : 2;
}

void Engine::armRhythmSyncStart() noexcept
{
    rhythmSyncStartArmed.store (true, std::memory_order_release);
}

void Engine::disarmRhythmSyncStart() noexcept
{
    rhythmSyncStartArmed.store (false, std::memory_order_release);
}

bool Engine::isRhythmSyncStartArmed() const noexcept
{
    return rhythmSyncStartArmed.load (std::memory_order_acquire);
}

Engine::~Engine()
{
    shuttingDown.store (true);

    // let a running scan notice and unwind before the engine disappears
    for (int i = 0; i < 40 && scanRunning.load(); ++i)
        juce::Thread::sleep (50);

    stopAudio();
}

void Engine::startAudio()
{
    if (audioRunning.exchange (true))
        return;

    juce::Logger::writeToLog ("[surface] opening audio device");
    juce::String audioStateText = pendingAudioStateXml;
    pendingAudioStateXml.clear();

    auto trySavedState = [this] (const juce::String& text, const char* label) -> bool
    {
        if (text.isEmpty())
            return false;

        auto xml = juce::XmlDocument::parse (text);

        if (xml == nullptr || ! xml->hasTagName ("DEVICESETUP"))
            return false;

        const auto err = devices.initialise (0, 2, xml.get(), true);

        if (err.isEmpty())
            return true;

        juce::Logger::writeToLog (juce::String ("[surface] saved audio settings failed (") + label
                                  + "): " + err);
        return false;
    };

    bool restored = false;

    // Always prefer the last working ASIO state first when its driver is available.
    {
        const auto lastAsio = getAppDir().getChildFile ("audio-last-asio.xml");

        if (lastAsio.existsAsFile())
            restored = trySavedState (lastAsio.loadFileAsString(), "last ASIO");
    }

    if (! restored)
        restored = trySavedState (audioStateText, "live");

    if (! restored)
    {
        const auto savedAudio = getAppDir().getChildFile ("audio-state.xml");

        if (savedAudio.existsAsFile())
            restored = trySavedState (savedAudio.loadFileAsString(), "saved");
    }

    juce::String error;

    if (! restored)
        error = initialiseAudioFallback();

    if (error.isNotEmpty())
    {
        audioError = error;
        juce::Logger::writeToLog ("[surface] audio init error: " + error);
    }
    else
    {
        audioError.clear();
    }

    const auto midiDevices = juce::MidiInput::getAvailableDevices();

    if (pendingMidiInputs)
    {
        for (const auto& device : midiDevices)
            devices.setMidiInputDeviceEnabled (device.identifier, pendingMidiInputIds.contains (device.identifier));

        pendingMidiInputs = false;
    }
    else
    {
        bool anyEnabled = false;

        for (const auto& device : midiDevices)
            if (devices.isMidiInputDeviceEnabled (device.identifier))
                anyEnabled = true;

        // first run: listen to every keyboard, unless the user turned that off
        if (! anyEnabled && autoEnableMidi.load())
            for (const auto& device : midiDevices)
                devices.setMidiInputDeviceEnabled (device.identifier, true);
    }

    devices.addMidiInputDeviceCallback (juce::String(), this);
    juce::Logger::writeToLog ("[surface] MIDI inputs: " + juce::String (midiDevices.size()));

    if (auto* device = devices.getCurrentAudioDevice())
    {
        sampleRate = device->getCurrentSampleRate();
        blockSize = device->getCurrentBufferSizeSamples();
        juce::Logger::writeToLog ("[surface] device " + device->getName()
                                  + " " + juce::String (sampleRate.load()) + " Hz / "
                                  + juce::String (blockSize.load()) + " samples");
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
    if (audioRunning.load (std::memory_order_relaxed))
        saveAudioState();

    audioRunning.store (false);
    devices.removeAudioCallback (this);
    devices.removeMidiInputDeviceCallback (juce::String(), this);
    devices.closeAudioDevice();
}

juce::String Engine::initialiseAudioFallback()
{
    juce::String error = devices.initialiseWithDefaultDevices (0, 2);

    if (error.isEmpty())
        return {};

    // A saved or previous device type can be unavailable (unplugged USB audio,
    // a missing ASIO/PortAudio driver, etc.). Try every installed device type
    // with its default output before giving up.
    for (auto* type : devices.getAvailableDeviceTypes())
    {
        if (type == nullptr)
            continue;

        const auto typeName = type->getTypeName();
        devices.setCurrentAudioDeviceType (typeName, true);
        error = devices.initialiseWithDefaultDevices (0, 2);

        if (error.isEmpty())
        {
            juce::Logger::writeToLog ("[surface] audio fallback to " + typeName);
            return {};
        }
    }

    return error;
}

void Engine::saveAudioState()
{
    const auto xmlText = createAudioStateXml();

    if (xmlText.isEmpty())
        return;

    const auto folder = getAppDir();
    const auto asioFile = folder.getChildFile ("audio-last-asio.xml");
    const auto stateFile = folder.getChildFile ("audio-state.xml");
    auto* device = devices.getCurrentAudioDevice();
    const auto typeName = device != nullptr ? device->getTypeName() : juce::String();

    if (typeName.containsIgnoreCase ("ASIO"))
    {
        if (! stateFile.replaceWithText (xmlText))
            juce::Logger::writeToLog ("[surface] could not save audio-state.xml");

        if (! asioFile.replaceWithText (xmlText))
            juce::Logger::writeToLog ("[surface] could not save audio-last-asio.xml");
    }
    else
    {
        // A non-ASIO fallback must never replace a remembered ASIO setup.
        bool stateIsAsio = false;

        if (stateFile.existsAsFile())
        {
            if (auto stateXml = juce::XmlDocument::parse (stateFile.loadFileAsString()))
                stateIsAsio = stateXml->getStringAttribute ("deviceType").containsIgnoreCase ("ASIO");
        }

        if (! asioFile.existsAsFile() && ! stateIsAsio)
        {
            if (! stateFile.replaceWithText (xmlText))
                juce::Logger::writeToLog ("[surface] could not save audio-state.xml");
        }
    }
}

juce::String Engine::createAudioStateXml() const
{
    if (auto xml = devices.createStateXml())
        return xml->toString (juce::XmlElement::TextFormat().singleLine());

    auto* device = devices.getCurrentAudioDevice();

    if (device == nullptr)
        return {};

    const auto setup = devices.getAudioDeviceSetup();
    juce::XmlElement xml ("DEVICESETUP");
    xml.setAttribute ("deviceType", device->getTypeName());
    xml.setAttribute ("audioOutputDeviceName", setup.outputDeviceName);
    xml.setAttribute ("audioInputDeviceName", setup.inputDeviceName);
    xml.setAttribute ("audioDeviceRate", device->getCurrentSampleRate());
    xml.setAttribute ("audioDeviceBufferSize", device->getCurrentBufferSizeSamples());

    if (! setup.useDefaultInputChannels)
        xml.setAttribute ("audioDeviceInChans", setup.inputChannels.toString (2));

    if (! setup.useDefaultOutputChannels)
        xml.setAttribute ("audioDeviceOutChans", setup.outputChannels.toString (2));

    return xml.toString (juce::XmlElement::TextFormat().singleLine());
}

void Engine::applyAudioStateXml (const juce::String& xmlText)
{
    if (xmlText.isEmpty())
        return;

    if (! audioRunning.load (std::memory_order_relaxed))
    {
        pendingAudioStateXml = xmlText;
        return;
    }

    auto xml = juce::XmlDocument::parse (xmlText);

    if (xml == nullptr || ! xml->hasTagName ("DEVICESETUP"))
        return;

    const auto err = devices.initialise (0, 2, xml.get(), true);

    if (err.isNotEmpty())
    {
        juce::Logger::writeToLog ("[surface] session audio settings could not be applied: " + err);
        const auto fallback = initialiseAudioFallback();

        if (fallback.isNotEmpty())
            juce::Logger::writeToLog ("[surface] audio fallback failed: " + fallback);
    }
}

void Engine::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    applyDeviceFormat (device);
}

void Engine::applyDeviceFormat (juce::AudioIODevice* device)
{
    const double newSampleRate = device != nullptr ? device->getCurrentSampleRate() : 44100.0;
    int newBlockSize = device != nullptr ? device->getCurrentBufferSizeSamples() : 512;

    if (newSampleRate <= 0.0)
        return;

    if (newBlockSize <= 0)
        newBlockSize = 512;

    {
        const juce::SpinLock::ScopedLockType lock (graphLock);
        sampleRate = newSampleRate;
        blockSize = newBlockSize;

        inputBuffer.setSize (2, blockSize, false, true, true);
        outputBuffer.setSize (2, blockSize, false, true, true);
        lastOutput.setSize (2, blockSize, false, true, true);
        lastOutput.clear();
        incomingMidi.ensureSize (8192);
        shapedMidi.ensureSize (8192);
        uiMidiBuffer.ensureSize (8192);
        filterScratch.ensureSize (8192);

        if (rhythmPlayer != nullptr)
            rhythmPlayer->prepare (newSampleRate, newBlockSize);
    }

    if (metronome != nullptr && ! activeMetronomeStyle.isEmpty())
        setMetronomeStyle (activeMetronomeStyle);

    midiCollector.reset (newSampleRate);
    uiMidi.reset (newSampleRate);
    keyboard.reset();

    prepareAllNodes();

    juce::Logger::writeToLog ("[surface] prepared " + juce::String ((int) entries.size())
                              + " nodes at " + juce::String (sampleRate.load()) + " Hz / "
                              + juce::String (blockSize.load()) + " samples");
}

void Engine::checkDeviceRate()
{
    auto* device = devices.getCurrentAudioDevice();

    if (device == nullptr)
        return;

    const double rate = device->getCurrentSampleRate();
    int samples = device->getCurrentBufferSizeSamples();

    if (rate <= 0.0)
        return;

    if (samples <= 0)
        samples = blockSize.load();

    if (std::abs (rate - sampleRate.load()) < 0.5 && samples == blockSize.load())
        return;

    // the ASIO control panel can change the rate without telling the app, which
    // leaves every plugin running at the old rate and therefore off pitch
    juce::Logger::writeToLog ("[surface] device changed to " + juce::String (rate, 0)
                              + " Hz / " + juce::String (samples)
                              + " samples; re-preparing plugins");

    applyDeviceFormat (device);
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

void Engine::handleIncomingMidiMessage (juce::MidiInput* source, const juce::MidiMessage& message)
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    juce::MidiMessage processed = message;

    if (source != nullptr)
    {
        const auto deviceId = source->getIdentifier();
        MidiInputSettings settings;

        {
            const juce::SpinLock::ScopedLockType lock (midiInputSettingsLock);
            const auto found = midiInputSettings.find (deviceId);

            if (found != midiInputSettings.end())
                settings = found->second;

            auto& live = midiInputLive[deviceId];
            live.lastActivityMs = now;

            if (message.isNoteOnOrOff())
            {
                const int note = juce::jlimit (0, 127, message.getNoteNumber());
                const bool off = message.isNoteOff() || message.getVelocity() == 0;
                live.lastNote = note;
                live.notesEverSeen.set ((size_t) note);

                if (off) live.activeNotes.reset ((size_t) note);
                else     live.activeNotes.set ((size_t) note);

                live.lastText = juce::String ("Note ") + juce::MidiMessage::getMidiNoteName (note, true, true, 3)
                                + (off ? juce::String (" off") : "  vel " + juce::String (message.getVelocity()));
            }
            else if (message.isController())
            {
                live.lastText = "CC " + juce::String (message.getControllerNumber()) + " = "
                                + juce::String (message.getControllerValue());
            }
            else if (message.isPitchWheel())
            {
                live.lastText = "Pitch " + juce::String (message.getPitchWheelValue());
            }
            else if (message.isProgramChange())
            {
                live.lastText = "Program " + juce::String (message.getProgramChangeNumber());
            }
            else if (message.isMidiClock())
            {
                live.lastText = "Clock";
            }
        }

        bool blocked = false;

        if (settings.channelFilter > 0 && message.getChannel() > 0
            && message.getChannel() != settings.channelFilter)
            blocked = true;

        if (message.isNoteOnOrOff() && settings.blockNotes) blocked = true;

        if (message.isController() && settings.blockCc)
        {
            // Sustain and performance pedals are never swallowed by "block CC".
            const int cc = message.getControllerNumber();

            if (cc != 64 && cc != 66 && cc != 67 && cc != 68 && cc != 69)
                blocked = true;
        }

        if (message.isPitchWheel() && settings.blockPitch) blocked = true;
        if (message.isProgramChange() && settings.blockProgram) blocked = true;
        if (message.isMidiClock() && settings.blockClock) blocked = true;
        if (message.isSysEx() && settings.blockSysex) blocked = true;

        if (blocked)
            return;

        // Sync Start: the first incoming MIDI note arms the style to begin.
        if (message.isNoteOn() && message.getVelocity() > 0
            && rhythmSyncStartArmed.exchange (false, std::memory_order_acq_rel))
        {
            if (rhythmPlayer != nullptr && rhythmPlayer->isKitLoaded()
                && rhythmStylePointer.load (std::memory_order_acquire) != nullptr)
            {
                if (! rhythmPlayer->isPlaying())
                {
                    rhythmPlayer->setPlaying (true);
                    juce::Logger::writeToLog ("[surface] rhythm sync start: MIDI note started styles");
                }
            }
        }

        if (settings.transposeSemitones != 0 && message.isNoteOnOrOff())
            processed.setNoteNumber (juce::jlimit (0, 127, message.getNoteNumber() + settings.transposeSemitones));
    }

    midiCollector.addMessageToQueue (message);
    lastMidiActivityMs.store (now, std::memory_order_relaxed);

    // external MIDI clock: 24 ticks per quarter note
    if (message.isMidiClock())
    {
        const double last = clockLastTickMs.load (std::memory_order_relaxed);

        if (last > 0.0 && now - last > 1.0 && now - last < 1500.0)
            clockIntervalMs.store (now - last, std::memory_order_relaxed);

        clockLastTickMs.store (now, std::memory_order_relaxed);
    }

    // MIDI learn must not depend on the audio callback: if processing is
    // suspended (plugin editor open, device change) the CC would never be seen.
    if (message.isController() && ccLearning.load())
    {
        const int cc = message.getControllerNumber();

        // Sustain and pedals pass through normally, but never get learned.
        if (isCcLearnable (cc))
        {
            const int nodeId = ccLearnNode.load();
            const int paramIndex = ccLearnParam.load();

            if (nodeId >= 0 && paramIndex >= 0)
            {
                const int channel = message.getChannel();

                {
                    const juce::SpinLock::ScopedLockType lock (midiInLock);
                    setCcMapping (cc, channel, nodeId, paramIndex);
                }

                learnedCc.store (cc);
                learnedChannel.store (channel);
                ccLearning.store (false);
            }
        }
    }

    recordPerformance (message);

    if (source == nullptr)
        return;

    juce::MidiMessage nodeMessage = processed;
    const int globalTranspose = midiTranspose.load (std::memory_order_relaxed);
    if (globalTranspose != 0 && nodeMessage.isNoteOnOrOff())
        nodeMessage.setNoteNumber (juce::jlimit (0, 127, nodeMessage.getNoteNumber() + globalTranspose));

    // A mapped controller drives its learned plugin parameter directly via applyCc.
    // Do not also hand the raw CC to the plugin graph: plugins with built-in CC
    // maps (e.g. MONTAGE CC7 = Performance volume) would move a second control.
    const bool mappedController = message.isController()
        && isMappedController (message.getControllerNumber(), message.getChannel());

    const juce::SpinLock::ScopedLockType lock (midiInLock);

    if (! mappedController)
        perDeviceMidi[source->getIdentifier()].addEvent (nodeMessage, 0);
}

void Engine::recordPerformance (const juce::MidiMessage& message)
{
    if (message.isController())
    {
        const int cc = message.getControllerNumber();
        if (cc == 1) lastModWheel.store (message.getControllerValue(), std::memory_order_relaxed);
        else if (cc == 11) lastExpression.store (message.getControllerValue(), std::memory_order_relaxed);
    }
    else if (message.isPitchWheel())
    {
        lastPitchBend.store (message.getPitchWheelValue(), std::memory_order_relaxed);
    }
}

std::bitset<128> Engine::getActiveMidiInputNotes() const
{
    std::bitset<128> result;
    const juce::SpinLock::ScopedLockType lock (midiInputSettingsLock);

    for (const auto& entry : midiInputLive)
        result |= entry.second.activeNotes;

    return result | injectedActiveNotes;
}

Engine::MidiInputSettings Engine::getMidiInputSettings (const juce::String& deviceId) const
{
    const juce::SpinLock::ScopedLockType lock (midiInputSettingsLock);
    const auto found = midiInputSettings.find (deviceId);
    return found != midiInputSettings.end() ? found->second : MidiInputSettings();
}

void Engine::setMidiInputSettings (const juce::String& deviceId, const MidiInputSettings& settings)
{
    if (deviceId.isEmpty())
        return;

    MidiInputSettings clean = settings;
    clean.transposeSemitones = juce::jlimit (-24, 24, clean.transposeSemitones);
    clean.channelFilter = juce::jlimit (0, 16, clean.channelFilter);

    {
        const juce::SpinLock::ScopedLockType lock (midiInputSettingsLock);
        midiInputSettings[deviceId] = clean;
    }

    saveMidiInputSettings();
}

bool Engine::isMidiInputNoteActive (const juce::String& deviceId, int note) const
{
    if (note < 0 || note > 127) return false;
    const juce::SpinLock::ScopedLockType lock (midiInputSettingsLock);
    const auto found = midiInputLive.find (deviceId);
    return found != midiInputLive.end() && found->second.activeNotes.test ((size_t) note);
}

double Engine::getMidiInputLastActivityMs (const juce::String& deviceId) const
{
    const juce::SpinLock::ScopedLockType lock (midiInputSettingsLock);
    const auto found = midiInputLive.find (deviceId);
    return found != midiInputLive.end() ? found->second.lastActivityMs : 0.0;
}

int Engine::getMidiInputLastNote (const juce::String& deviceId) const
{
    const juce::SpinLock::ScopedLockType lock (midiInputSettingsLock);
    const auto found = midiInputLive.find (deviceId);
    return found != midiInputLive.end() ? found->second.lastNote : -1;
}

juce::String Engine::getMidiInputLastText (const juce::String& deviceId) const
{
    const juce::SpinLock::ScopedLockType lock (midiInputSettingsLock);
    const auto found = midiInputLive.find (deviceId);
    return found != midiInputLive.end() ? found->second.lastText : juce::String();
}

void Engine::panicMidiInput (const juce::String& deviceId)
{
    {
        const juce::SpinLock::ScopedLockType lock (midiInputSettingsLock);
        const auto found = midiInputLive.find (deviceId);

        if (found != midiInputLive.end())
            found->second.activeNotes.reset();
    }

    panic();
}

void Engine::loadMidiInputSettings()
{
    const auto file = getAppDir().getChildFile ("midi-input-settings.xml");
    if (! file.existsAsFile())
        return;

    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr)
        return;

    const juce::SpinLock::ScopedLockType lock (midiInputSettingsLock);

    for (auto* element : xml->getChildWithTagNameIterator ("Input"))
    {
        const auto id = element->getStringAttribute ("device");
        if (id.isEmpty())
            continue;

        MidiInputSettings s;
        s.transposeSemitones = juce::jlimit (-24, 24, element->getIntAttribute ("transpose", 0));
        s.channelFilter = juce::jlimit (0, 16, element->getIntAttribute ("channel", 0));
        s.blockNotes = element->getBoolAttribute ("blockNotes", false);
        s.blockCc = element->getBoolAttribute ("blockCc", false);
        s.blockPitch = element->getBoolAttribute ("blockPitch", false);
        s.blockProgram = element->getBoolAttribute ("blockProgram", false);
        s.blockClock = element->getBoolAttribute ("blockClock", false);
        s.blockSysex = element->getBoolAttribute ("blockSysex", false);
        midiInputSettings[id] = s;
    }
}

void Engine::saveMidiInputSettings() const
{
    std::map<juce::String, MidiInputSettings> copy;

    {
        const juce::SpinLock::ScopedLockType lock (midiInputSettingsLock);
        copy = midiInputSettings;
    }

    juce::XmlElement root ("MidiInputSettings");

    for (const auto& entry : copy)
    {
        auto* element = root.createNewChildElement ("Input");
        element->setAttribute ("device", entry.first);
        element->setAttribute ("transpose", entry.second.transposeSemitones);
        element->setAttribute ("channel", entry.second.channelFilter);
        element->setAttribute ("blockNotes", entry.second.blockNotes);
        element->setAttribute ("blockCc", entry.second.blockCc);
        element->setAttribute ("blockPitch", entry.second.blockPitch);
        element->setAttribute ("blockProgram", entry.second.blockProgram);
        element->setAttribute ("blockClock", entry.second.blockClock);
        element->setAttribute ("blockSysex", entry.second.blockSysex);
    }

    getAppDir().getChildFile ("midi-input-settings.xml").replaceWithText (root.toString());
}

void Engine::injectMidiMessage (const juce::MidiMessage& message)
{
    lastMidiActivityMs.store (juce::Time::getMillisecondCounterHiRes(), std::memory_order_relaxed);
    recordPerformance (message);

    if (message.isNoteOnOrOff())
    {
        const int note = juce::jlimit (0, 127, message.getNoteNumber());
        const juce::SpinLock::ScopedLockType lock (midiInputSettingsLock);
        const bool off = message.isNoteOff() || message.getVelocity() == 0;
        if (off) injectedActiveNotes.reset ((size_t) note);
        else injectedActiveNotes.set ((size_t) note);
    }

    juce::MidiMessage shaped = message;

    const int channelFilter = midiChannelFilter.load (std::memory_order_relaxed);
    if (channelFilter != 0 && shaped.getChannel() != channelFilter)
        return;

    const int transpose = midiTranspose.load (std::memory_order_relaxed);
    if (transpose != 0 && shaped.isNoteOnOrOff())
        shaped.setNoteNumber (juce::jlimit (0, 127, shaped.getNoteNumber() + transpose));

    const int curve = velocityCurve.load (std::memory_order_relaxed);
    if (shaped.isNoteOn() && curve != 0)
    {
        const auto curveValue = curve == 1 ? 0.7f : 1.4f;
        const auto scaled = std::pow (shaped.getVelocity() / 127.0f, curveValue) * 127.0f;
        shaped.setVelocity ((juce::uint8) juce::jlimit (1, 127, (int) std::round (scaled)));
    }

    // uiMidi always feeds the graph input, even when dedicated MIDI input nodes are wired
    uiMidi.addMessageToQueue (shaped);
}

void Engine::sendMidiMessage (const juce::MidiMessage& message)
{
    uiMidi.addMessageToQueue (message);
}

void Engine::injectCc (int channel, int cc, int value)
{
    if (ccLearning.load())
    {
        if (isCcLearnable (cc))
        {
            const int nodeId = ccLearnNode.load();
            const int paramIndex = ccLearnParam.load();

            if (nodeId >= 0 && paramIndex >= 0)
            {
                {
                    const juce::SpinLock::ScopedLockType lock (midiInLock);
                    setCcMapping (cc, channel, nodeId, paramIndex);
                }

                learnedCc.store (cc);
                learnedChannel.store (channel);
                ccLearning.store (false);
            }
        }

        return;
    }

    const juce::SpinLock::ScopedLockType lock (midiInLock);
    applyCc (cc, channel, value);
}

void Engine::panic()
{
    for (int channel = 1; channel <= 16; ++channel)
    {
        uiMidi.addMessageToQueue (juce::MidiMessage::allNotesOff (channel));
        uiMidi.addMessageToQueue (juce::MidiMessage::allSoundOff (channel));
    }

    keyboard.allNotesOff (1);
}

//==============================================================================
void Engine::rebuildMappedCcMask() noexcept
{
    for (auto& channelMask : mappedCcMask)
        for (auto& word : channelMask)
            word.store (0, std::memory_order_relaxed);

    for (const auto& mapping : ccMappings)
    {
        const int cc = juce::jlimit (0, 127, mapping.cc);
        const int channel = juce::jlimit (0, 16, mapping.channel);
        mappedCcMask[(size_t) channel][(size_t) (cc >> 6)].fetch_or (
            (juce::uint64) 1 << (cc & 63), std::memory_order_release);
    }
}

bool Engine::isMappedController (int cc, int channel) const noexcept
{
    if (cc < 0 || cc > 127)
        return false;

    const int ch = juce::jlimit (0, 16, channel);
    const int word = cc >> 6;
    const juce::uint64 bit = (juce::uint64) 1 << (cc & 63);

    if ((mappedCcMask[0][(size_t) word].load (std::memory_order_acquire) & bit) != 0)
        return true;

    return ch > 0
        && (mappedCcMask[(size_t) ch][(size_t) word].load (std::memory_order_acquire) & bit) != 0;
}

void Engine::pushMidiEvent (const juce::MidiMessage& message)
{
    MidiEvent event;

    if (message.isController())
    {
        event.type = 0;
        event.data1 = message.getControllerNumber();
        event.data2 = message.getControllerValue();
    }
    else if (message.isNoteOn())
    {
        event.type = 1;
        event.data1 = message.getNoteNumber();
        event.data2 = message.getVelocity();
    }
    else if (message.isNoteOff())
    {
        event.type = 2;
        event.data1 = message.getNoteNumber();
        event.data2 = message.getVelocity();
    }
    else
    {
        return;
    }

    event.channel = message.getChannel();

    const auto write = midiWriteIndex.load (std::memory_order_relaxed);
    const auto read = midiReadIndex.load (std::memory_order_acquire);

    if (write - read >= (juce::uint32) midiRingSize)
        return;

    midiRing[write % midiRingSize] = event;
    midiWriteIndex.store (write + 1, std::memory_order_release);
}

void Engine::applyCc (int cc, int channel, int value)
{
    for (const auto& mapping : ccMappings)
    {
        if (mapping.cc != cc)
            continue;

        if (mapping.channel != 0 && mapping.channel != channel)
            continue;

        if (auto* pluginNode = dynamic_cast<PluginNode*> (findNode (mapping.nodeId)))
            pluginNode->setParameterValue (mapping.paramIndex, value / 127.0f);
    }
}

void Engine::pumpMidiEvents()
{
    if (midiMapDirty.exchange (false))
        saveMidiMap();

    // hardware feedback: the audio thread writes, this thread sends. A lock-free
    // fifo means no message is dropped when the other thread is busy.
    for (;;)
    {
        const auto scope = midiOutFifo.read (1);

        if (scope.blockSize1 == 0 && scope.blockSize2 == 0)
            break;

        const int index = scope.blockSize1 > 0 ? scope.startIndex1 : scope.startIndex2;
        const auto& message = midiOutMessages[(size_t) index];

        {
            const juce::ScopedLock lock (midiOutLock);

            for (auto& entry : midiOuts)
                if (entry.second != nullptr)
                    entry.second->sendMessageNow (message);
        }
    }

    auto read = midiReadIndex.load (std::memory_order_relaxed);
    const auto write = midiWriteIndex.load (std::memory_order_acquire);

    while (read != write)
    {
        const auto event = midiRing[read % midiRingSize];
        ++read;

        juce::String line = "Ch " + juce::String (event.channel) + "  ";

        if (event.type == 0)
            line += "CC " + juce::String (event.data1) + "   " + juce::String (event.data2);
        else
            line += (event.type == 1 ? "Note on  " : "Note off  ") + juce::String (event.data1)
                    + "   " + juce::String (event.data2);

        midiMonitor.push_back (line);

        if (midiMonitor.size() > 40)
            midiMonitor.erase (midiMonitor.begin());

        if (event.type == 0)
        {
            // learn happens on the MIDI thread now, so the ring only replays
            // mappings for hardware CC (UI CC is never pushed into the ring)
            const juce::SpinLock::ScopedTryLockType lock (midiInLock);

            if (lock.isLocked())
                applyCc (event.data1, event.channel, event.data2);
        }
    }

    midiReadIndex.store (read, std::memory_order_release);

    const int learnNodeId = parameterLearnNode.load();

    if (learnNodeId < 0)
        return;

    auto* pluginNode = dynamic_cast<PluginNode*> (findNode (learnNodeId));

    if (pluginNode == nullptr)
    {
        cancelParameterLearn();
        return;
    }

    const int count = juce::jmin (parameterLearnCount, pluginNode->getParameterCount());

    // take the parameter that moved the most, and only after it has held that
    // lead for a few passes: automation and LFOs drift, a hand turns one knob
    int best = -1;
    float bestMove = 0.0f;

    for (int i = 0; i < count; ++i)
    {
        if (! juce::isPositiveAndBelow (i, (int) parameterSnapshot.size()))
            continue;

        const float move = std::abs (pluginNode->getParameterValue (i) - parameterSnapshot[(size_t) i]);

        if (move > bestMove)
        {
            bestMove = move;
            best = i;
        }
    }

    if (best < 0 || bestMove < 0.02f)
    {
        parameterLearnCandidate = -1;
        return;
    }

    if (best == parameterLearnCandidate)
        ++parameterLearnStable;
    else
    {
        parameterLearnCandidate = best;
        parameterLearnStable = 0;
    }

    if (parameterLearnStable < 3)
        return;

    learnedParameter.store (best);
    parameterLearnNode.store (-1);
    parameterLearnCandidate = -1;
    parameterLearnStable = 0;
    parameterSnapshot.clear();
    juce::Logger::writeToLog ("[surface] parameter learn: " + juce::String (best)
                              + " moved " + juce::String (bestMove, 3));
}

bool Engine::beginCcLearn (int nodeId, int paramIndex)
{
    // without a parameter there is nothing to map, so arming would just eat the
    // next CC and confuse the user
    if (nodeId < 0 || paramIndex < 0)
        return false;

    // only a real plugin can have a parameter mapped to a CC
    if (dynamic_cast<PluginNode*> (findNode (nodeId)) == nullptr)
        return false;

    ccLearnNode.store (nodeId);
    ccLearnParam.store (paramIndex);
    learnedCc.store (-1);
    learnedChannel.store (0);
    ccLearning.store (true);
    return true;
}

void Engine::cancelCcLearn()
{
    ccLearning.store (false);
    ccLearnNode.store (-1);
    ccLearnParam.store (-1);
}

int Engine::findCcForParameter (int nodeId, int paramIndex, int& channel) const
{
    for (const auto& mapping : ccMappings)
    {
        if (mapping.nodeId == nodeId && mapping.paramIndex == paramIndex)
        {
            channel = mapping.channel;
            return mapping.cc;
        }
    }

    channel = 0;
    return -1;
}

void Engine::clearCcMapping (int nodeId, int paramIndex)
{
    ccMappings.erase (std::remove_if (ccMappings.begin(), ccMappings.end(),
                                      [nodeId, paramIndex] (const CcMapping& mapping)
                                      {
                                          return mapping.nodeId == nodeId
                                                 && mapping.paramIndex == paramIndex;
                                      }),
                      ccMappings.end());
    rebuildMappedCcMask();
    saveMidiMap();
}

void Engine::setCcMapping (int cc, int channel, int nodeId, int paramIndex)
{
    clearCcMapping (nodeId, paramIndex);

    CcMapping mapping;
    mapping.cc = cc;
    mapping.channel = channel;
    mapping.nodeId = nodeId;
    mapping.paramIndex = paramIndex;
    ccMappings.push_back (mapping);
    rebuildMappedCcMask();
    midiMapDirty.store (true);   // written from the message thread, never here

    juce::Logger::writeToLog ("[surface] MIDI learn: CC " + juce::String (cc) + " ch "
                              + juce::String (channel) + " -> node " + juce::String (nodeId)
                              + " param " + juce::String (paramIndex));
}

int Engine::takeLearnedCc (int& channel)
{
    channel = learnedChannel.load();
    return learnedCc.exchange (-1);
}

void Engine::clearAllCcMappings()
{
    ccMappings.clear();
    rebuildMappedCcMask();
    saveMidiMap();
}

juce::String Engine::describeCcMappings() const
{
    juce::StringArray lines;

    for (const auto& mapping : ccMappings)
    {
        auto* node = findNode (mapping.nodeId);
        auto* pluginNode = dynamic_cast<PluginNode*> (node);

        const auto deviceName = pluginNode != nullptr ? pluginNode->getName() : juce::String ("device");
        const auto parameterName = pluginNode != nullptr
                                       ? pluginNode->getParameterName (mapping.paramIndex)
                                       : juce::String();

        lines.add ("CC " + juce::String (mapping.cc)
                   + (mapping.channel > 0 ? "  ch " + juce::String (mapping.channel)
                                          : "  all channels")
                   + "  ->  " + deviceName
                   + (parameterName.isNotEmpty() ? " / " + parameterName : juce::String()));
    }

    return lines.isEmpty() ? "No MIDI mappings yet. Use Edit on Visual, select a widget, then MIDI -> Learn."
                           : lines.joinIntoString ("\n");
}

bool Engine::beginParameterLearn (int nodeId)
{
    auto* pluginNode = dynamic_cast<PluginNode*> (findNode (nodeId));

    if (pluginNode == nullptr || pluginNode->getParameterCount() == 0)
        return false;

    // every parameter is learnable; a plugin with 1000+ controls must expose all of them
    parameterLearnCount = pluginNode->getParameterCount();
    parameterSnapshot.resize ((size_t) parameterLearnCount);

    for (int i = 0; i < parameterLearnCount; ++i)
        parameterSnapshot[(size_t) i] = pluginNode->getParameterValue (i);

    learnedParameter.store (-1);
    parameterLearnCandidate = -1;
    parameterLearnStable = 0;
    parameterLearnNode.store (nodeId);
    juce::Logger::writeToLog ("[surface] parameter learn armed on node " + juce::String (nodeId));
    return true;
}

void Engine::cancelParameterLearn()
{
    parameterLearnNode.store (-1);
    parameterSnapshot.clear();
    parameterLearnCount = 0;
    parameterLearnCandidate = -1;
    parameterLearnStable = 0;
}

int Engine::takeLearnedParameter()
{
    return learnedParameter.exchange (-1);
}

void Engine::saveMidiMap()
{
    juce::XmlElement root ("MidiMap");

    for (const auto& mapping : ccMappings)
    {
        auto* element = root.createNewChildElement ("Map");
        element->setAttribute ("cc", mapping.cc);
        element->setAttribute ("channel", mapping.channel);
        element->setAttribute ("node", mapping.nodeId);
        element->setAttribute ("param", mapping.paramIndex);
    }

    root.writeTo (getAppDir().getChildFile ("midi-map.xml"));
}

void Engine::loadMidiMap()
{
    const auto file = getAppDir().getChildFile ("midi-map.xml");

    if (! file.existsAsFile())
        return;

    auto xml = juce::XmlDocument::parse (file);

    if (xml == nullptr)
        return;

    ccMappings.clear();

    for (auto* element : xml->getChildWithTagNameIterator ("Map"))
    {
        CcMapping mapping;
        mapping.cc = element->getIntAttribute ("cc", -1);
        mapping.channel = element->getIntAttribute ("channel", 0);
        mapping.nodeId = element->getIntAttribute ("node", -1);
        mapping.paramIndex = element->getIntAttribute ("param", -1);

        if (mapping.cc >= 0 && mapping.cc < 128 && mapping.nodeId >= 2 && mapping.paramIndex >= 0)
            ccMappings.push_back (mapping);
    }

    rebuildMappedCcMask();
}

void Engine::audioDeviceIOCallbackWithContext (const float* const* inputChannelData,
                                               int numInputChannels,
                                               float* const* outputChannelData,
                                               int numOutputChannels,
                                               int numSamples,
                                               const juce::AudioIODeviceCallbackContext&)
{
    const juce::ScopedNoDenormals noDenormals;

    for (int ch = 0; ch < numOutputChannels; ++ch)
        if (outputChannelData[ch] != nullptr)
            juce::FloatVectorOperations::clear (outputChannelData[ch], numSamples);

    const double cpuStartMs = juce::Time::getMillisecondCounterHiRes();
    const juce::SpinLock::ScopedTryLockType lock (graphLock);

    if (! lock.isLocked())
    {
        // the message thread is editing the graph: repeat the last block instead
        // of dropping to silence, which was audible as a click
        if (lastOutput.getNumSamples() >= numSamples)
            for (int ch = 0; ch < juce::jmin (2, numOutputChannels); ++ch)
                if (outputChannelData[ch] != nullptr)
                    juce::FloatVectorOperations::copy (outputChannelData[ch],
                                                       lastOutput.getReadPointer (ch), numSamples);

        return;
    }

    if (numSamples <= 0 || inputBuffer.getNumSamples() < numSamples || outputBuffer.getNumSamples() < numSamples)
        return;

    incomingMidi.clear();
    midiCollector.removeNextBlockOfMessages (incomingMidi, numSamples);

    const int channelFilter = midiChannelFilter.load (std::memory_order_relaxed);
    const int transpose = midiTranspose.load (std::memory_order_relaxed);
    const int curve = velocityCurve.load (std::memory_order_relaxed);

    if (channelFilter != 0 || transpose != 0 || curve != 0)
    {
        shapedMidi.clear();
        juce::MidiBuffer& shaped = shapedMidi;

        for (const auto metadata : incomingMidi)
        {
            auto message = metadata.getMessage();

            if (channelFilter != 0 && message.getChannel() != channelFilter)
                continue;

            if (transpose != 0 && message.isNoteOnOrOff())
                message.setNoteNumber (juce::jlimit (0, 127, message.getNoteNumber() + transpose));

            if (message.isNoteOn() && curve != 0)
            {
                const auto curveValue = curve == 1 ? 0.7f : 1.4f;
                const auto scaled = std::pow (message.getVelocity() / 127.0f, curveValue) * 127.0f;
                message.setVelocity ((juce::uint8) juce::jlimit (1, 127, (int) std::round (scaled)));
            }

            pushMidiEvent (message);
            shaped.addEvent (message, metadata.samplePosition);
        }

        incomingMidi.swapWith (shaped);
    }
    else
    {
        for (const auto metadata : incomingMidi)
            pushMidiEvent (metadata.getMessage());
    }

    uiMidiBuffer.clear();
    uiMidi.removeNextBlockOfMessages (uiMidiBuffer, numSamples);

    // deliberately not pushed into the learn/monitor ring: a widget's own CC
    // must not be learned by itself, nor re-applied through the mappings

    inputBuffer.clear();
    for (int ch = 0; ch < juce::jmin (2, numInputChannels); ++ch)
        if (inputChannelData[ch] != nullptr)
            inputBuffer.copyFrom (ch, 0, inputChannelData[ch], numSamples);

    outputBuffer.clear();
    processGraph (numSamples);

    const bool metroOn = metronomeOn.load (std::memory_order_relaxed);
    const double sr = juce::jmax (1.0, sampleRate.load());
    const double userBpm = bpm.load (std::memory_order_relaxed);
    const double nowMs = juce::Time::getMillisecondCounterHiRes();
    const double lastTick = clockLastTickMs.load (std::memory_order_relaxed);
    const bool externalClock = lastTick > 0.0 && (nowMs - lastTick) < 1000.0;
    clockExternal.store (externalClock, std::memory_order_relaxed);

    double useBpm = userBpm;

    if (externalClock && followExternalClock.load (std::memory_order_relaxed))
    {
        const double interval = clockIntervalMs.load (std::memory_order_relaxed);

        if (interval > 1.0)
            useBpm = juce::jlimit (30.0, 300.0, 60000.0 / (interval * 24.0));
    }

    effectiveBpm.store (useBpm, std::memory_order_relaxed);

    const bool clockSend = sendMidiClock.load (std::memory_order_relaxed);

    if (metroOn && outputBuffer.getNumChannels() >= 2 && metronome != nullptr)
    {
        // count-in: the first bars after switching on have the click only
        if (! lastMetronomeOn)
            countInBeatsLeft = (double) countInBars.load (std::memory_order_relaxed) * 4.0;

        const double beatsThisBlock = (double) numSamples / (sr * 60.0 / juce::jmax (1.0, useBpm));
        countInBeatsLeft = juce::jmax (0.0, countInBeatsLeft - beatsThisBlock);

        metronome->params.clickEnabled = true;
        metronome->params.patternEnabled = patternEnabled.load (std::memory_order_relaxed)
                                           && countInBeatsLeft <= 0.0;
        metronome->params.clickVolume = clickVolume.load (std::memory_order_relaxed);
        metronome->params.patternVolume = patternVolume.load (std::memory_order_relaxed);
        metronome->params.everyNBeats = clickEveryN.load (std::memory_order_relaxed);

        metronome->process (outputBuffer.getWritePointer (0),
                            outputBuffer.getWritePointer (1),
                            numSamples, true, useBpm);
    }

    if (rhythmPlayer != nullptr)
        rhythmPlayer->process (outputBuffer, numSamples, useBpm);

    if (clockSend)
    {
        const juce::ScopedTryLock lock (midiOutLock);

        if (lock.isLocked())
        {
            const auto sendClockMessage = [this] (const juce::MidiMessage& message)
            {
                for (auto& entry : midiOuts)
                    if (entry.second != nullptr)
                        entry.second->sendMessageNow (message);
            };

            if (metroOn != lastMetronomeOn)
                sendClockMessage (metroOn ? juce::MidiMessage::midiStart()
                                          : juce::MidiMessage::midiStop());

            if (metroOn)
            {
                const double tickSamples = sr * 60.0 / (juce::jmax (1.0, useBpm) * 24.0);
                midiClockAccum += (double) numSamples;

                while (midiClockAccum >= tickSamples)
                {
                    midiClockAccum -= tickSamples;
                    sendClockMessage (juce::MidiMessage::midiClock());
                }
            }
            else
            {
                midiClockAccum = 0.0;
            }
        }
    }
    else
    {
        midiClockAccum = 0.0;
    }

    lastMetronomeOn = metroOn;

    // Master fader after every source (plugins, metronome, rhythm bus), then a
    // single output limiter so the summed mix cannot clip.
    outputBuffer.applyGain (masterGain.load (std::memory_order_relaxed));

    for (int ch = 0; ch < juce::jmin (2, outputBuffer.getNumChannels()); ++ch)
    {
        float* d = outputBuffer.getWritePointer (ch);

        for (int i = 0; i < numSamples; ++i)
        {
            const float x = d[i];
            const float ax = std::abs (x);

            if (ax > 0.8f)
            {
                const float y = 0.8f + 0.2f * std::tanh ((ax - 0.8f) / 0.2f);
                d[i] = x < 0.0f ? -y : y;
            }
        }
    }

    masterPeakL.store (outputBuffer.getMagnitude (0, 0, numSamples), std::memory_order_relaxed);

    if (lastOutput.getNumSamples() >= numSamples)
        for (int ch = 0; ch < juce::jmin (2, outputBuffer.getNumChannels()); ++ch)
            lastOutput.copyFrom (ch, 0, outputBuffer, ch, 0, numSamples);
    masterPeakR.store (outputBuffer.getMagnitude (juce::jmin (1, outputBuffer.getNumChannels() - 1), 0, numSamples),
                       std::memory_order_relaxed);

    for (int ch = 0; ch < juce::jmin (2, numOutputChannels); ++ch)
        if (outputChannelData[ch] != nullptr)
            juce::FloatVectorOperations::copy (outputChannelData[ch],
                                               outputBuffer.getReadPointer (ch),
                                               numSamples);

    const double elapsedMs = juce::Time::getMillisecondCounterHiRes() - cpuStartMs;
    const double periodMs = 1000.0 * (double) numSamples / sr;
    const float instant = (float) juce::jlimit (0.0, 100.0, elapsedMs / juce::jmax (0.1, periodMs) * 100.0);
    cpuUsage.store (cpuUsage.load (std::memory_order_relaxed) * 0.92f + instant * 0.08f,
                    std::memory_order_relaxed);
}

namespace
{
void filterMidiByChannel (juce::MidiBuffer& buffer, juce::MidiBuffer& scratch, int channel)
{
    if (channel <= 0 || buffer.isEmpty())
        return;

    scratch.clear();

    for (const auto metadata : buffer)
    {
        const auto message = metadata.getMessage();

        if (message.getChannel() == 0 || message.getChannel() == channel)
            scratch.addEvent (message, metadata.samplePosition);
    }

    buffer.swapWith (scratch);
}
} // namespace

void Engine::processGraph (int numSamples)
{
    const bool soloActive = anyNodeSoloed();

    // with dedicated MIDI-in nodes, the global input stops duplicating their events
    bool hasMidiInputNodes = false;

    for (const auto& entry : entries)
        if (entry.node->isMidiInput())
            hasMidiInputNodes = true;

    // drain per-device MIDI once per block, without blocking the audio thread
    deviceMidiSnapshot.clear();

    {
        const juce::SpinLock::ScopedTryLockType lock (midiInLock);

        if (lock.isLocked())
            deviceMidiSnapshot.swap (perDeviceMidi);
    }

    // which MIDI channel each device listens on, taken from the part rows
    std::array<int, numParts> partNodes {};
    std::array<int, numParts> partChans {};

    for (int i = 0; i < numParts; ++i)
    {
        partNodes[(size_t) i] = partNode[(size_t) i].load (std::memory_order_relaxed);
        partChans[(size_t) i] = partChannel[(size_t) i].load (std::memory_order_relaxed);
    }

    const auto channelFor = [&partNodes, &partChans] (int nodeId) -> int
    {
        if (nodeId < 0)
            return 0;

        for (int i = 0; i < numParts; ++i)
            if (partNodes[(size_t) i] == nodeId)
                return partChans[(size_t) i];

        return 0;
    };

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

            node->midiBuffer.addEvents (uiMidiBuffer, 0, -1, 0);

            if (! hasMidiInputNodes)
            {
                for (const auto metadata : incomingMidi)
                {
                    const auto message = metadata.getMessage();

                    if (message.isController()
                        && isMappedController (message.getControllerNumber(), message.getChannel()))
                        continue;

                    node->midiBuffer.addEvent (message, metadata.samplePosition);
                }
            }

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

        if (node->isMidiInput())
        {
            if (auto* midiNode = dynamic_cast<MidiInputNode*> (node))
            {
                const auto found = deviceMidiSnapshot.find (midiNode->getDeviceId());

                if (found != deviceMidiSnapshot.end())
                {
                    // hardware notes from dedicated input nodes also light the Visual piano
                    for (const auto metadata : found->second)
                    {
                        const auto message = metadata.getMessage();

                        if (message.isNoteOnOrOff() || message.isAllNotesOff())
                            keyboard.processNextMidiEvent (message);
                    }

                    node->midiBuffer.addEvents (found->second, 0, -1, 0);
                }
            }
        }

        // a part's channel must shape the MIDI before the device sees it
        filterMidiByChannel (node->midiBuffer, filterScratch, channelFor (nodeId));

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

        if (node->isMidiOutput())
            for (const auto metadata : node->midiBuffer)
                sendMidiOut (metadata.getMessage());

        node->updatePeak (node->buffer, numSamples);

        float nodeGain = node->gain.load (std::memory_order_relaxed);

        if (node->muted.load (std::memory_order_relaxed))
            nodeGain = 0.0f;
        else if (soloActive
                 && ! node->soloed.load (std::memory_order_relaxed)
                 && ! node->isInput()
                 && ! node->isOutput())
            nodeGain = 0.0f;

        node->buffer.applyGain (nodeGain);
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

int Engine::addMidiInputNode (const juce::String& deviceId, const juce::String& deviceName)
{
    const int id = nextId;

    auto node = std::make_unique<MidiInputNode> (id, deviceId,
                                                 deviceName.isNotEmpty() ? deviceName
                                                                         : juce::String ("MIDI In"));
    node->prepare (sampleRate, blockSize);

    {
        const juce::SpinLock::ScopedLockType lock (graphLock);
        positions[id] = defaultPositionForNewNode();
        entries.push_back ({ id, std::move (node) });
        ++nextId;
        rebuildOrder();
    }

    juce::Logger::writeToLog ("[surface] added MIDI in node " + juce::String (id) + " for " + deviceName);

    // wire it to the first instrument so it is useful straight away
    for (const auto& entry : entries)
    {
        if (dynamic_cast<PluginNode*> (entry.node.get()) != nullptr)
        {
            connectNodes (id, entry.id);
            break;
        }
    }

    notifyGraphChanged();
    return id;
}

int Engine::addMidiOutputNode()
{
    const int id = nextId;

    auto node = std::make_unique<MidiOutputNode> (id);
    node->prepare (sampleRate, blockSize);

    {
        const juce::SpinLock::ScopedLockType lock (graphLock);
        positions[id] = defaultPositionForNewNode();
        entries.push_back ({ id, std::move (node) });
        ++nextId;
        rebuildOrder();
    }

    juce::Logger::writeToLog ("[surface] added MIDI out node " + juce::String (id));
    notifyGraphChanged();
    return id;
}

void Engine::toggleMidiOutputDevice (const juce::String& identifier)
{
    if (identifier.isEmpty())
        return;

    bool wasActive = false;

    {
        const juce::ScopedLock lock (midiOutLock);
        wasActive = midiOuts.count (identifier) > 0;
    }

    if (wasActive)
    {
        std::unique_ptr<juce::MidiOutput> closing;

        {
            const juce::ScopedLock lock (midiOutLock);
            const auto found = midiOuts.find (identifier);

            if (found != midiOuts.end())
            {
                closing = std::move (found->second);
                midiOuts.erase (found);
            }
        }

        closing.reset();   // close outside the lock
        juce::Logger::writeToLog ("[surface] midi out closed: " + identifier);
        return;
    }

    std::unique_ptr<juce::MidiOutput> opened;

    for (const auto& device : juce::MidiOutput::getAvailableDevices())
    {
        if (device.identifier != identifier)
            continue;

        opened = juce::MidiOutput::openDevice (device.identifier);
        juce::Logger::writeToLog (opened != nullptr ? "[surface] midi out opened: " + device.name
                                                    : "[surface] midi out failed: " + device.name);
        break;
    }

    if (opened == nullptr)
        return;

    const juce::ScopedLock lock (midiOutLock);
    midiOuts[identifier] = std::move (opened);
}

bool Engine::isMidiOutputDeviceActive (const juce::String& identifier) const
{
    const juce::ScopedLock lock (midiOutLock);
    return midiOuts.count (identifier) > 0;
}

juce::StringArray Engine::getMidiOutputDevices() const
{
    juce::StringArray result;
    const juce::ScopedLock lock (midiOutLock);

    for (const auto& entry : midiOuts)
        result.add (entry.first);

    return result;
}

void Engine::setMidiOutputDevices (const juce::StringArray& identifiers)
{
    // close outputs that are not in the new set
    std::vector<std::unique_ptr<juce::MidiOutput>> closing;

    {
        const juce::ScopedLock lock (midiOutLock);

        for (auto it = midiOuts.begin(); it != midiOuts.end();)
        {
            if (identifiers.contains (it->first))
            {
                ++it;
            }
            else
            {
                closing.push_back (std::move (it->second));
                it = midiOuts.erase (it);
            }
        }
    }

    closing.clear();

    for (const auto& identifier : identifiers)
        if (identifier.isNotEmpty() && ! isMidiOutputDeviceActive (identifier))
            toggleMidiOutputDevice (identifier);
}

void Engine::setMidiOutputDevice (const juce::String& identifier)
{
    // open the port first: holding the lock across device creation makes the
    // audio thread drop blocks for as long as the driver takes
    std::unique_ptr<juce::MidiOutput> opened;

    if (identifier.isNotEmpty())
    {
        for (const auto& device : juce::MidiOutput::getAvailableDevices())
        {
            if (device.identifier != identifier)
                continue;

            opened = juce::MidiOutput::openDevice (device.identifier);

            juce::Logger::writeToLog (opened != nullptr ? "[surface] midi out opened: " + device.name
                                                        : "[surface] midi out failed: " + device.name);
            break;
        }
    }

    std::unique_ptr<juce::MidiOutput> previous;
    const juce::ScopedLock lock (midiOutLock);

    for (auto& entry : midiOuts)
        previous = std::move (entry.second);

    midiOuts.clear();

    if (opened != nullptr)
        midiOuts[identifier] = std::move (opened);
}

juce::String Engine::getMidiOutputDevice() const
{
    const juce::ScopedLock lock (midiOutLock);

    if (! midiOuts.empty())
        return midiOuts.begin()->first;

    return {};
}

void Engine::sendMidiOut (const juce::MidiMessage& message)
{
    // never block or do device I/O here: the audio thread calls this
    const auto scope = midiOutFifo.write (1);

    if (scope.blockSize1 > 0)
        midiOutMessages[(size_t) scope.startIndex1] = message;
    else if (scope.blockSize2 > 0)
        midiOutMessages[(size_t) scope.startIndex2] = message;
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

        // a bypassed plugin never hears the note-offs, so its voices would hang
        if (shouldBypass)
            panic();

        notifyGraphChanged();
    }
}

bool Engine::isNodeBypassed (int nodeId) const
{
    if (auto* node = findNode (nodeId))
        return node->bypassed.load (std::memory_order_relaxed);

    return false;
}

void Engine::setNodeMuted (int nodeId, bool shouldMute)
{
    // no graph notification: mixes poll this state, and rebuilding strips
    // from inside a strip's own click handler would delete it mid-callback
    if (auto* node = findNode (nodeId))
        node->muted.store (shouldMute, std::memory_order_relaxed);
}

void Engine::setNodeSoloed (int nodeId, bool shouldSolo)
{
    if (auto* node = findNode (nodeId))
        node->soloed.store (shouldSolo, std::memory_order_relaxed);
}

bool Engine::isNodeSoloed (int nodeId) const
{
    if (auto* node = findNode (nodeId))
        return node->soloed.load (std::memory_order_relaxed);

    return false;
}

bool Engine::anyNodeSoloed() const
{
    for (const auto& entry : entries)
        if (entry.node->soloed.load (std::memory_order_relaxed))
            return true;

    return false;
}

void Engine::setNodeGain (int nodeId, float newGain)
{
    // fader moves are cheap to lose, and marking the session dirty on every
    // pixel of a drag would trigger an autosave (and an audio dropout) constantly
    if (auto* node = findNode (nodeId))
    {
        node->gain.store (newGain, std::memory_order_relaxed);
        sessionDirty.store (true, std::memory_order_relaxed);
    }
}

float Engine::getNodeGain (int nodeId) const
{
    if (auto* node = findNode (nodeId))
        return node->gain.load (std::memory_order_relaxed);

    return 1.0f;
}

void Engine::setNodeColour (int nodeId, juce::Colour colour)
{
    if (auto* node = findNode (nodeId))
    {
        node->setColour (colour);
        node->setColourOverridden (true);
        markSessionChanged();
        notifyGraphChanged();
    }
}

void Engine::setNodeColourOverride (int nodeId, juce::Colour colour, bool overridden)
{
    if (auto* node = findNode (nodeId))
    {
        node->setColour (colour);
        node->setColourOverridden (overridden);
        markSessionChanged();
    }
}

void Engine::setNodeMixColourOverride (int nodeId, juce::Colour colour, bool overridden)
{
    if (auto* node = findNode (nodeId))
    {
        node->setMixColour (colour);
        node->setMixColourOverridden (overridden);
        markSessionChanged();
        notifyGraphChanged();
    }
}

float Engine::getMasterPeak (int channel) const
{
    return (channel == 0 ? masterPeakL : masterPeakR).load (std::memory_order_relaxed);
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
    source->getInstance()->suspendProcessing (true);
    source->getInstance()->getStateInformation (state);
    source->getInstance()->suspendProcessing (false);

    if (state.getSize() > 0)
        instance->setStateInformation (state.getData(), (int) state.getSize());

    const int id = nextId;

    auto copy = std::make_unique<PluginNode> (id, std::move (instance), source->getColour());
    copy->prepare (sampleRate, blockSize);
    copy->gain.store (source->gain.load (std::memory_order_relaxed));
    copy->bypassed.store (source->bypassed.load (std::memory_order_relaxed));
    copy->muted.store (source->muted.load (std::memory_order_relaxed));
    copy->soloed.store (source->soloed.load (std::memory_order_relaxed));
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

        // a part must not point at a device that no longer exists
        for (int part = 0; part < numParts; ++part)
            if (partNode[(size_t) part].load (std::memory_order_relaxed) == nodeId)
                partNode[(size_t) part].store (-1, std::memory_order_relaxed);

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
    // step down until the spot is free, so a new device never lands on top of one
    constexpr int nodeWidth = 168;
    constexpr int nodeHeight = 72;
    constexpr int step = 96;

    juce::Point<int> candidate { 300, 110 };

    for (int attempt = 0; attempt < 24; ++attempt)
    {
        bool clashes = false;

        for (const auto& entry : entries)
        {
            const auto found = positions.find (entry.id);

            if (found == positions.end())
                continue;

            const juce::Rectangle<int> existing (found->second.x - 8, found->second.y - 8,
                                                 nodeWidth + 16, nodeHeight + 16);

            if (existing.contains (candidate))
            {
                clashes = true;
                break;
            }
        }

        if (! clashes)
            return candidate;

        candidate.y += step;
    }

    return candidate;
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
    markSessionChanged();

    if (onGraphChanged)
        onGraphChanged();
}

void Engine::markSessionChanged() noexcept
{
    dirty.store (true, std::memory_order_relaxed);
    sessionDirty.store (true, std::memory_order_relaxed);
}

juce::File Engine::getAutosaveFile() const
{
    return getAppDir().getChildFile ("autosave.rig");
}

void Engine::setPartNode (int part, int nodeId)
{
    if (! juce::isPositiveAndBelow (part, numParts))
        return;

    partNode[(size_t) part].store (nodeId, std::memory_order_relaxed);
    markSessionChanged();
}

void Engine::setPartChannel (int part, int channel)
{
    if (! juce::isPositiveAndBelow (part, numParts))
        return;

    partChannel[(size_t) part].store (juce::jlimit (0, 16, channel), std::memory_order_relaxed);
    markSessionChanged();
}

int Engine::getPartNode (int part) const
{
    if (! juce::isPositiveAndBelow (part, numParts))
        return -1;

    return partNode[(size_t) part].load (std::memory_order_relaxed);
}

int Engine::getPartChannel (int part) const
{
    if (! juce::isPositiveAndBelow (part, numParts))
        return 0;

    return partChannel[(size_t) part].load (std::memory_order_relaxed);
}

void Engine::writeAutosaveIfDirty()
{
    if (! dirty.load (std::memory_order_relaxed))
        return;

    const double now = juce::Time::getMillisecondCounterHiRes();

    if (now - lastAutosaveMs < 8000.0)
        return;

    lastAutosaveMs = now;
    if (saveSession (getAutosaveFile(), false))
        dirty.store (false, std::memory_order_relaxed);
}

void Engine::markCleanExit()
{
    // flush anything still pending, or the last few edits vanish
    if (dirty.load (std::memory_order_relaxed))
    {
        lastAutosaveMs = 0.0;
        writeAutosaveIfDirty();
    }

    if (dirty.load (std::memory_order_relaxed))
    {
        juce::Logger::writeToLog ("[surface] clean-exit marker not written because autosave failed");
        return;
    }

    dirty.store (false, std::memory_order_relaxed);
    getAppDir().getChildFile ("clean-exit.txt").replaceWithText ("ok");
}

bool Engine::lastExitWasCrash() const
{
    return crashedLastTime;
}

//==============================================================================
bool Engine::saveSession (const juce::File& file, bool includePluginState)
{
    struct SavedNode
    {
        int id;
        juce::Point<int> position;
        juce::String description;
        juce::String state;
        juce::String type;          // "plugin", "midiout" or "midiin"
        juce::String device;
        juce::String name;
        float gain = 1.0f;
        bool muted = false;
        bool soloed = false;
        juce::uint32 colour = 0;
        bool colourOverride = false;
        juce::uint32 mixColour = 0;
        bool mixColourOverride = false;
        PluginNode* plugin = nullptr;   // state is read outside the graph lock
    };

    std::vector<SavedNode> savedNodes;
    std::vector<std::pair<int, int>> savedConnections;

    {
        const juce::SpinLock::ScopedLockType lock (graphLock);

        for (const auto& entry : entries)
        {
            if (entry.node->isMidiInput())
            {
                auto* midiNode = dynamic_cast<MidiInputNode*> (entry.node.get());

                SavedNode saved;
                saved.id = entry.id;
                saved.type = "midiin";
                saved.device = midiNode != nullptr ? midiNode->getDeviceId() : juce::String();
                saved.name = entry.node->getName();
                const auto position = positions.find (entry.id);
                saved.position = position != positions.end() ? position->second : juce::Point<int>();
                saved.colour = entry.node->getColour().getARGB();
                saved.colourOverride = entry.node->isColourOverridden();
                saved.mixColour = entry.node->getMixColour().getARGB();
                saved.mixColourOverride = entry.node->isMixColourOverridden();
                savedNodes.push_back (std::move (saved));
                continue;
            }

            if (entry.node->isMidiOutput())
            {
                SavedNode saved;
                saved.id = entry.id;
                saved.type = "midiout";
                const auto position = positions.find (entry.id);
                saved.position = position != positions.end() ? position->second : juce::Point<int>();
                saved.colour = entry.node->getColour().getARGB();
                saved.colourOverride = entry.node->isColourOverridden();
                saved.mixColour = entry.node->getMixColour().getARGB();
                saved.mixColourOverride = entry.node->isMixColourOverridden();
                savedNodes.push_back (std::move (saved));
                continue;
            }

            auto* pluginNode = dynamic_cast<PluginNode*> (entry.node.get());
            if (pluginNode == nullptr || pluginNode->getInstance() == nullptr)
                continue;

            SavedNode saved;
            saved.type = "plugin";
            saved.id = entry.id;
            const auto position = positions.find (entry.id);
            saved.position = position != positions.end() ? position->second : juce::Point<int>();

            if (auto descriptionXml = pluginNode->getDescription().createXml())
                saved.description = descriptionXml->toString (juce::XmlElement::TextFormat().singleLine());

            saved.plugin = pluginNode;
            saved.gain = pluginNode->gain.load (std::memory_order_relaxed);
            saved.muted = pluginNode->muted.load (std::memory_order_relaxed);
            saved.soloed = pluginNode->soloed.load (std::memory_order_relaxed);
            saved.colour = pluginNode->getColour().getARGB();
            saved.colourOverride = pluginNode->isColourOverridden();
            saved.mixColour = pluginNode->getMixColour().getARGB();
            saved.mixColourOverride = pluginNode->isMixColourOverridden();

            savedNodes.push_back (std::move (saved));
        }

        savedConnections = connections;
    }

    // Reading plugin state can block or deadlock: some plugins marshal it back to
    // the message thread, which is exactly where this runs. Autosave therefore
    // stores structure only, and state is captured on an explicit Save.
    if (includePluginState)
    {
        for (auto& saved : savedNodes)
        {
            if (saved.plugin == nullptr || saved.plugin->getInstance() == nullptr)
                continue;

            auto* instance = saved.plugin->getInstance();
            instance->suspendProcessing (true);
            juce::MemoryBlock state;
            instance->getStateInformation (state);
            instance->suspendProcessing (false);
            saved.state = state.toBase64Encoding();
        }
    }

    juce::ValueTree tree ("SurfaceSession");
    tree.setProperty ("version", 1, nullptr);

    for (const auto& saved : savedNodes)
    {
        juce::ValueTree nodeTree ("Node");
        nodeTree.setProperty ("id", saved.id, nullptr);
        nodeTree.setProperty ("type", saved.type, nullptr);

        if (saved.device.isNotEmpty())
            nodeTree.setProperty ("device", saved.device, nullptr);

        if (saved.name.isNotEmpty())
            nodeTree.setProperty ("name", saved.name, nullptr);
        nodeTree.setProperty ("x", saved.position.x, nullptr);
        nodeTree.setProperty ("y", saved.position.y, nullptr);
        nodeTree.setProperty ("description", saved.description, nullptr);
        nodeTree.setProperty ("state", saved.state, nullptr);
        nodeTree.setProperty ("gain", (double) saved.gain, nullptr);
        nodeTree.setProperty ("muted", saved.muted, nullptr);
        nodeTree.setProperty ("soloed", saved.soloed, nullptr);
        nodeTree.setProperty ("colour", (int) saved.colour, nullptr);
        nodeTree.setProperty ("colourOverride", saved.colourOverride, nullptr);
        nodeTree.setProperty ("mixColour", (int) saved.mixColour, nullptr);
        nodeTree.setProperty ("mixColourOverride", saved.mixColourOverride, nullptr);
        tree.appendChild (nodeTree, nullptr);
    }

    for (const auto& connection : savedConnections)
    {
        juce::ValueTree connectionTree ("Connection");
        connectionTree.setProperty ("from", connection.first, nullptr);
        connectionTree.setProperty ("to", connection.second, nullptr);
        tree.appendChild (connectionTree, nullptr);
    }

    for (int i = 0; i < numParts; ++i)
    {
        const int node = partNode[(size_t) i].load (std::memory_order_relaxed);

        if (node < 0)
            continue;

        juce::ValueTree partTree ("Part");
        partTree.setProperty ("index", i, nullptr);
        partTree.setProperty ("node", node, nullptr);
        partTree.setProperty ("channel", partChannel[(size_t) i].load (std::memory_order_relaxed), nullptr);
        tree.appendChild (partTree, nullptr);
    }

    // learned CC mappings travel with the session, not only in midi-map.xml
    for (const auto& mapping : ccMappings)
    {
        juce::ValueTree ccTree ("Cc");
        ccTree.setProperty ("cc", mapping.cc, nullptr);
        ccTree.setProperty ("channel", mapping.channel, nullptr);
        ccTree.setProperty ("node", mapping.nodeId, nullptr);
        ccTree.setProperty ("param", mapping.paramIndex, nullptr);
        tree.appendChild (ccTree, nullptr);
    }

    // audio device setup travels with the session
    {
        const auto audioXmlText = createAudioStateXml();

        if (audioXmlText.isNotEmpty())
        {
            juce::ValueTree audioTree ("AudioState");
            audioTree.setProperty ("xml", audioXmlText, nullptr);
            tree.appendChild (audioTree, nullptr);
        }
    }

    // global MIDI routing / shaping and enabled hardware devices
    {
        juce::ValueTree midiTree ("MidiRouting");
        midiTree.setProperty ("channelFilter", midiChannelFilter.load (std::memory_order_relaxed), nullptr);
        midiTree.setProperty ("transpose", midiTranspose.load (std::memory_order_relaxed), nullptr);
        midiTree.setProperty ("velocityCurve", velocityCurve.load (std::memory_order_relaxed), nullptr);

        for (const auto& input : juce::MidiInput::getAvailableDevices())
        {
            if (! devices.isMidiInputDeviceEnabled (input.identifier))
                continue;

            juce::ValueTree inputTree ("Input");
            inputTree.setProperty ("device", input.identifier, nullptr);
            midiTree.appendChild (inputTree, nullptr);
        }

        for (const auto& id : getMidiOutputDevices())
        {
            juce::ValueTree outputTree ("Output");
            outputTree.setProperty ("device", id, nullptr);
            midiTree.appendChild (outputTree, nullptr);
        }

        tree.appendChild (midiTree, nullptr);
    }

    // metronome state and options
    {
        juce::ValueTree metroTree ("Metronome");
        metroTree.setProperty ("on", metronomeOn.load (std::memory_order_relaxed), nullptr);
        metroTree.setProperty ("bpm", bpm.load (std::memory_order_relaxed), nullptr);
        metroTree.setProperty ("style", activeMetronomeStyle, nullptr);
        metroTree.setProperty ("clickVolume", (double) clickVolume.load (std::memory_order_relaxed), nullptr);
        metroTree.setProperty ("patternVolume", (double) patternVolume.load (std::memory_order_relaxed), nullptr);
        metroTree.setProperty ("patternEnabled", patternEnabled.load (std::memory_order_relaxed), nullptr);
        metroTree.setProperty ("clickEveryN", clickEveryN.load (std::memory_order_relaxed), nullptr);
        metroTree.setProperty ("countInBars", countInBars.load (std::memory_order_relaxed), nullptr);
        metroTree.setProperty ("followClock", followExternalClock.load (std::memory_order_relaxed), nullptr);
        metroTree.setProperty ("sendClock", sendMidiClock.load (std::memory_order_relaxed), nullptr);
        tree.appendChild (metroTree, nullptr);
    }

    bool saved = false;
    if (auto xml = tree.createXml())
    {
        // write beside the target and swap, so a crash mid-write cannot corrupt it
        const auto temp = file.getSiblingFile (file.getFileName() + ".tmp");

        if (xml->writeTo (temp))
            saved = temp.moveFileTo (file);
        else
            saved = false;

        if (! saved)
            saved = xml->writeTo (file);

        if (saved)
            temp.deleteFile();
    }

    if (! saved)
    {
        juce::Logger::writeToLog ("[surface] failed to save session to " + file.getFullPathName());
        return false;
    }

    juce::Logger::writeToLog ("[surface] saved session to " + file.getFullPathName());
    return true;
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

    // build everything first, so a bad file cannot wipe the rig that is open
    struct Pending
    {
        int id = 0;
        juce::Point<int> position;
        std::unique_ptr<Node> node;
    };

    std::vector<Pending> pending;
    std::vector<std::pair<int, int>> savedConnections;
    std::vector<std::pair<int, std::pair<int, int>>> savedParts;   // index, {node, channel}
    std::vector<std::array<int, 4>> savedCcs;                       // cc, channel, node, param
    juce::StringArray missing;
    int highestId = 1;

    juce::String savedAudioXml;
    bool savedMidiRouting = false;
    int savedChannelFilter = 0, savedTranspose = 0, savedVelocityCurve = 0;
    juce::StringArray savedMidiInputs, savedMidiOutputs;

    bool savedMetro = false;
    bool savedMetroOn = false, savedPatternEnabled = true;
    bool savedFollowClock = false, savedSendClock = false;
    double savedBpm = 120.0;
    float savedClickVolume = 0.9f, savedPatternVolume = 0.7f;
    int savedClickEveryN = 2, savedCountInBars = 0;
    juce::String savedMetroStyle;

    const auto applySavedColours = [] (Node& node, const juce::XmlElement& child)
    {
        const auto storedColour = (juce::uint32) child.getIntAttribute ("colour", 0);
        const bool colourOverride = child.getBoolAttribute ("colourOverride", false);

        if (storedColour != 0)
            node.setColour (juce::Colour (storedColour));
        node.setColourOverridden (colourOverride);

        const auto storedMixColour = (juce::uint32) child.getIntAttribute ("mixColour", 0);
        const bool mixColourOverride = child.getBoolAttribute (
            "mixColourOverride", colourOverride);
        if (storedMixColour != 0)
            node.setMixColour (juce::Colour (storedMixColour));
        else if (colourOverride)
            node.setMixColour (juce::Colour (storedColour));
        node.setMixColourOverridden (mixColourOverride);
    };

    for (int i = 0; i < xml->getNumChildElements(); ++i)
    {
        auto* child = xml->getChildElement (i);
        if (child == nullptr)
            continue;

        if (child->hasTagName ("Node"))
        {
            const auto type = child->getStringAttribute ("type");

            if (type == "midiin" || type == "midiout")
            {
                const int id = child->getIntAttribute ("id", 1);
                highestId = juce::jmax (highestId, id);

                std::unique_ptr<Node> node;

                if (type == "midiin")
                    node = std::make_unique<MidiInputNode> (id,
                                                            child->getStringAttribute ("device"),
                                                            child->getStringAttribute ("name", "MIDI In"));
                else
                    node = std::make_unique<MidiOutputNode> (id);

                applySavedColours (*node, *child);
                node->prepare (sampleRate, blockSize);

                Pending item;
                item.id = id;
                item.position = { child->getIntAttribute ("x", 300), child->getIntAttribute ("y", 150) };
                item.node = std::move (node);
                pending.push_back (std::move (item));
                continue;
            }

            auto descriptionXml = juce::XmlDocument::parse (child->getStringAttribute ("description"));

            juce::PluginDescription description;
            if (descriptionXml == nullptr || ! description.loadFromXml (*descriptionXml))
            {
                missing.add ("unknown device");
                continue;
            }

            juce::String loadError;
            auto instance = formatManager.createPluginInstance (description, sampleRate, blockSize, loadError);

            if (instance == nullptr)
            {
                missing.add (description.name);
                juce::Logger::writeToLog ("[surface] session plugin failed: " + description.name
                                          + " - " + loadError);
                continue;
            }

            juce::MemoryBlock state;
            state.fromBase64Encoding (child->getStringAttribute ("state"));
            if (state.getSize() > 0)
                instance->setStateInformation (state.getData(), (int) state.getSize());

            const int id = child->getIntAttribute ("id", 1);
            highestId = juce::jmax (highestId, id);

            auto node = std::make_unique<PluginNode> (id, std::move (instance), colourForNode (id));
            node->prepare (sampleRate, blockSize);
            node->gain.store ((float) child->getDoubleAttribute ("gain", 1.0), std::memory_order_relaxed);
            node->muted.store (child->getBoolAttribute ("muted", false), std::memory_order_relaxed);
            node->soloed.store (child->getBoolAttribute ("soloed", false), std::memory_order_relaxed);

            applySavedColours (*node, *child);

            Pending item;
            item.id = id;
            item.position = { child->getIntAttribute ("x", 300), child->getIntAttribute ("y", 150) };
            item.node = std::move (node);
            pending.push_back (std::move (item));
        }
        else if (child->hasTagName ("Connection"))
        {
            savedConnections.push_back ({ child->getIntAttribute ("from", -1),
                                          child->getIntAttribute ("to", -1) });
        }
        else if (child->hasTagName ("Part"))
        {
            const int index = child->getIntAttribute ("index", -1);

            if (juce::isPositiveAndBelow (index, numParts))
                savedParts.push_back ({ index, { child->getIntAttribute ("node", -1),
                                                 child->getIntAttribute ("channel", 0) } });
        }
        else if (child->hasTagName ("Cc"))
        {
            savedCcs.push_back ({ child->getIntAttribute ("cc", -1),
                                  child->getIntAttribute ("channel", 0),
                                  child->getIntAttribute ("node", -1),
                                  child->getIntAttribute ("param", -1) });
        }
        else if (child->hasTagName ("AudioState"))
        {
            savedAudioXml = child->getStringAttribute ("xml");
        }
        else if (child->hasTagName ("MidiRouting"))
        {
            savedMidiRouting = true;
            savedChannelFilter = child->getIntAttribute ("channelFilter", 0);
            savedTranspose = child->getIntAttribute ("transpose", 0);
            savedVelocityCurve = child->getIntAttribute ("velocityCurve", 0);

            for (auto* sub : child->getChildWithTagNameIterator ("Input"))
                savedMidiInputs.add (sub->getStringAttribute ("device"));

            for (auto* sub : child->getChildWithTagNameIterator ("Output"))
                savedMidiOutputs.add (sub->getStringAttribute ("device"));
        }
        else if (child->hasTagName ("Metronome"))
        {
            savedMetro = true;
            savedMetroOn = child->getBoolAttribute ("on", false);
            savedBpm = child->getDoubleAttribute ("bpm", 120.0);
            savedMetroStyle = child->getStringAttribute ("style");
            savedClickVolume = (float) child->getDoubleAttribute ("clickVolume", 0.9);
            savedPatternVolume = (float) child->getDoubleAttribute ("patternVolume", 0.7);
            savedPatternEnabled = child->getBoolAttribute ("patternEnabled", true);
            savedClickEveryN = child->getIntAttribute ("clickEveryN", 2);
            savedCountInBars = child->getIntAttribute ("countInBars", 0);
            savedFollowClock = child->getBoolAttribute ("followClock", false);
            savedSendClock = child->getBoolAttribute ("sendClock", false);
        }
    }

    lastLoadWarnings = missing.joinIntoString (", ");

    if (! missing.isEmpty())
        juce::Logger::writeToLog ("[surface] session missing plugins: " + lastLoadWarnings);

    // nothing at all could be rebuilt: keep the current rig and say why
    if (pending.empty() && ! missing.isEmpty())
    {
        error = "Could not load: " + lastLoadWarnings;
        return false;
    }

    newSession();

    {
        const juce::SpinLock::ScopedLockType lock (graphLock);

        for (auto& item : pending)
        {
            positions[item.id] = item.position;
            entries.push_back ({ item.id, std::move (item.node) });
        }

        connections.clear();

        for (const auto& connection : savedConnections)
        {
            // drop links to missing nodes, links into the input or out of the output,
            // and any link that would close a loop
            if (findNode (connection.first) == nullptr || findNode (connection.second) == nullptr)
                continue;

            if (connection.first == 1 || connection.second == 0
                || wouldCreateCycle (connection.first, connection.second))
                continue;

            connections.push_back (connection);
        }

        nextId = highestId + 1;

        for (const auto& part : savedParts)
        {
            partNode[(size_t) part.first].store (part.second.first, std::memory_order_relaxed);
            partChannel[(size_t) part.first].store (part.second.second, std::memory_order_relaxed);
        }

        rebuildOrder();
    }

    if (! savedCcs.empty())
    {
        ccMappings.clear();

        for (const auto& entry : savedCcs)
        {
            if (entry[0] < 0 || entry[2] < 2 || entry[3] < 0)
                continue;

            CcMapping mapping;
            mapping.cc = entry[0];
            mapping.channel = entry[1];
            mapping.nodeId = entry[2];
            mapping.paramIndex = entry[3];
            ccMappings.push_back (mapping);
        }

        rebuildMappedCcMask();
        saveMidiMap();
        juce::Logger::writeToLog ("[surface] restored " + juce::String ((int) ccMappings.size())
                                  + " CC mappings from the session");
    }

    if (savedAudioXml.isNotEmpty())
        applyAudioStateXml (savedAudioXml);

    if (savedMidiRouting)
    {
        setMidiChannelFilter (juce::jlimit (0, 16, savedChannelFilter));
        setMidiTranspose (juce::jlimit (-24, 24, savedTranspose));
        setVelocityCurve (juce::jlimit (0, 2, savedVelocityCurve));

        if (audioRunning.load (std::memory_order_relaxed))
        {
            for (const auto& input : juce::MidiInput::getAvailableDevices())
                devices.setMidiInputDeviceEnabled (input.identifier, savedMidiInputs.contains (input.identifier));
        }
        else
        {
            pendingMidiInputs = true;
            pendingMidiInputIds = savedMidiInputs;
        }

        setMidiOutputDevices (savedMidiOutputs);
    }

    if (savedMetro)
    {
        setMetronomeOn (savedMetroOn);
        setBpm (savedBpm);

        if (savedMetroStyle.isNotEmpty() && getMetronomeStyles().contains (savedMetroStyle))
            setMetronomeStyle (savedMetroStyle);

        setClickVolume (juce::jlimit (0.0f, 1.5f, savedClickVolume));
        setPatternVolume (juce::jlimit (0.0f, 1.5f, savedPatternVolume));
        setPatternEnabled (savedPatternEnabled);
        setClickEveryNBeats (savedClickEveryN);
        setCountInBars (savedCountInBars);
        setFollowExternalClock (savedFollowClock);
        setSendMidiClock (savedSendClock);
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

        for (int i = 0; i < numParts; ++i)
        {
            partNode[(size_t) i].store (-1, std::memory_order_relaxed);
            partChannel[(size_t) i].store (0, std::memory_order_relaxed);
        }

        rebuildOrder();
    }

    doomed.clear();
    selectedNode.store (0);
    notifyGraphChanged();
}

//==============================================================================
void Engine::scanPlugins (std::function<void()> onFinished)
{
    // a second scan would race the first one over plugins.xml
    if (scanRunning.exchange (true))
        return;

    auto thread = new PluginScanThread (*this, extraPluginPaths,
                                        [this, finished = std::move (onFinished)]() mutable
    {
        saveKnownPlugins();
        scanRunning.store (false);

        if (finished)
            finished();
    });
    thread->launchThread();
}

juce::File Engine::getAppDir() const
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("Surface");

    if (! dir.isDirectory())
    {
        // one-time move back if this machine ran the renamed build
        const auto legacy = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                                .getChildFile ("Ivory Host");

        if (legacy.isDirectory())
            legacy.copyDirectoryTo (dir);

        dir.createDirectory();
    }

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

void Engine::loadPluginSearchPaths()
{
    extraPluginPaths.clear();

    const auto file = getAppDir().getChildFile ("plugin-paths.txt");

    if (! file.existsAsFile())
        return;

    juce::StringArray lines;
    lines.addLines (file.loadFileAsString());
    lines.removeEmptyStrings();

    for (const auto& line : lines)
    {
        const juce::File folder (line.trim());
        if (folder.isDirectory())
            extraPluginPaths.addIfNotAlreadyThere (folder);
    }
}

void Engine::savePluginSearchPaths()
{
    juce::StringArray lines;

    for (const auto& folder : extraPluginPaths)
        lines.add (folder.getFullPathName());

    getAppDir().getChildFile ("plugin-paths.txt").replaceWithText (lines.joinIntoString ("\n"));
}

void Engine::addPluginSearchPath (const juce::File& folder)
{
    if (! folder.isDirectory())
        return;

    extraPluginPaths.addIfNotAlreadyThere (folder);
    savePluginSearchPaths();
    juce::Logger::writeToLog ("[surface] plugin path added: " + folder.getFullPathName());
}

void Engine::removePluginSearchPath (int index)
{
    if (! juce::isPositiveAndBelow (index, extraPluginPaths.size()))
        return;

    extraPluginPaths.remove (index);
    savePluginSearchPaths();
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

    return audioError.isNotEmpty() ? "Audio error: " + audioError : juce::String ("No audio device");
}

double Engine::getBlockLatencyMs() const
{
    if (auto* device = devices.getCurrentAudioDevice())
    {
        const double sr = juce::jmax (1.0, device->getCurrentSampleRate());
        const int latency = device->getOutputLatencyInSamples() > 0
                                ? device->getOutputLatencyInSamples()
                                : device->getCurrentBufferSizeSamples();
        return (double) latency * 1000.0 / sr;
    }

    return 0.0;
}

juce::String Engine::getStatusBarText() const
{
    auto* device = devices.getCurrentAudioDevice();

    if (device == nullptr)
        return audioError.isNotEmpty() ? "Audio error: " + audioError : juce::String ("No audio device");

    const double rate = device->getCurrentSampleRate();
    const int samples = device->getCurrentBufferSizeSamples();

    return juce::String (rate / 1000.0, 1) + " kHz  ·  " + juce::String (samples) + " samples  ·  "
           + juce::String (getBlockLatencyMs(), 1) + " ms  ·  CPU "
           + juce::String (juce::roundToInt (getCpuUsage())) + "%";
}

//==============================================================================
// metronome styles

namespace
{
std::vector<float> makeSimpleClick()
{
    // small two-part tick so the built-in style is not silence:
    // a sharp tick, then a softer hit ~51 ms later, like the reference shape
    constexpr int frames = (int) (48000.0 * 0.14);
    std::vector<float> click ((size_t) frames * 2, 0.0f);

    auto addHit = [&click, frames] (int startSample, float frequency, float level)
    {
        const int length = (int) (48000.0 * 0.05);

        for (int i = 0; i < length && startSample + i < frames; ++i)
        {
            const float t = (float) i / 48000.0f;
            const float envelope = std::exp (-t * 120.0f);
            const float value = std::sin (juce::MathConstants<float>::twoPi * frequency * t)
                                * envelope * level;

            click[(size_t) (startSample + i) * 2] += value;
            click[(size_t) (startSample + i) * 2 + 1] += value;
        }
    };

    addHit (0, 2200.0f, 0.6f);
    addHit ((int) (48000.0 * 0.051), 1700.0f, 0.35f);
    return click;
}

bool readStereoAudioFile (const juce::File& file, std::vector<float>& out, juce::String& error)
{
    if (! file.existsAsFile())
        return true;   // an optional pattern may be absent

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

    if (reader == nullptr)
    {
        error = "Could not read " + file.getFileName();
        return false;
    }

    juce::AudioBuffer<float> buffer ((int) reader->numChannels, (int) reader->lengthInSamples);
    reader->read (&buffer, 0, buffer.getNumSamples(), 0, true, true);

    const int channels = juce::jmax (1, (int) reader->numChannels);
    out.resize ((size_t) buffer.getNumSamples() * 2, 0.0f);

    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        out[(size_t) i * 2] = buffer.getSample (0, i);
        out[(size_t) i * 2 + 1] = buffer.getSample (juce::jmin (1, channels - 1), i);
    }

    return true;
}

juce::File metronomeFolderFor (const juce::File& appDir, const juce::String& name)
{
    const auto safe = name.retainCharacters ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -_");
    return appDir.getChildFile ("metronomes").getChildFile (safe.isEmpty() ? "style" : safe);
}
} // namespace

juce::StringArray Engine::getMetronomeStyles() const
{
    juce::StringArray names;

    for (const auto& style : metronomeStyles)
        names.add (style.name);

    return names;
}

void Engine::loadMetronomeStyles()
{
    metronomeStyles.clear();

    // the worship loop from the hand-off: real click, real hi-hat and bell bed
    MetronomeStyleData worship;
    worship.name = "Worship 50";
    worship.builtIn = true;
    worship.click.resize ((size_t) wl::kClickFrames * 2);
    worship.bed.resize ((size_t) wl::kBedFrames * 2);

    for (size_t i = 0; i < worship.click.size(); ++i)
        worship.click[i] = (float) wl::kClickData[i] / 32768.0f;

    for (size_t i = 0; i < worship.bed.size(); ++i)
        worship.bed[i] = (float) wl::kBedData[i] / 32768.0f;

    metronomeStyles.push_back (std::move (worship));

    // user styles: names plus files recorded in metronomes.xml
    const auto index = getAppDir().getChildFile ("metronomes.xml");

    if (auto xml = juce::XmlDocument::parse (index))
    {
        for (auto* element : xml->getChildWithTagNameIterator ("Style"))
        {
            const auto name = element->getStringAttribute ("name");
            const auto folder = metronomeFolderFor (getAppDir(), name);

            MetronomeStyleData style;
            style.name = name;
            style.builtIn = false;

            juce::String ignored;
            readStereoAudioFile (folder.getChildFile ("click.wav"), style.click, ignored);
            readStereoAudioFile (folder.getChildFile ("pattern.wav"), style.bed, ignored);

            if (! style.click.empty())
                metronomeStyles.push_back (std::move (style));
        }
    }

    for (const auto& style : metronomeStyles)
        juce::Logger::writeToLog ("[surface] metronome style '" + style.name + "': click "
                                  + juce::String ((int) (style.click.size() / 2)) + " frames, bed "
                                  + juce::String ((int) (style.bed.size() / 2)) + " frames");
}

void Engine::saveMetronomeStyles()
{
    juce::XmlElement root ("MetronomeStyles");

    for (const auto& style : metronomeStyles)
    {
        if (style.builtIn)
            continue;

        auto* element = root.createNewChildElement ("Style");
        element->setAttribute ("name", style.name);
    }

    root.writeTo (getAppDir().getChildFile ("metronomes.xml"));
}

void Engine::setMetronomeStyle (const juce::String& name)
{
    const MetronomeStyleData* chosen = nullptr;

    for (const auto& style : metronomeStyles)
        if (style.name == name)
            chosen = &style;

    if (chosen == nullptr && ! metronomeStyles.empty())
        chosen = &metronomeStyles.front();

    if (chosen == nullptr)
        return;

    auto engine = std::make_unique<MetronomeEngine>();
    engine->prepare (sampleRate, chosen->click, chosen->bed);

    juce::Logger::writeToLog ("[surface] metronome style '" + chosen->name + "' prepared: click frames "
                              + juce::String ((int) (chosen->click.size() / 2))
                              + ", bed frames " + juce::String ((int) (chosen->bed.size() / 2))
                              + " at " + juce::String (sampleRate.load(), 0) + " Hz");

    {
        const juce::SpinLock::ScopedLockType lock (graphLock);
        activeMetronomeStyle = chosen->name;
        metronome = std::move (engine);
    }
}

bool Engine::addMetronomeStyle (const juce::String& name, const juce::File& clickWav,
                                const juce::File& patternWav, juce::String& error)
{
    const auto trimmed = name.trim();

    if (trimmed.isEmpty())
    {
        error = "Give the style a name";
        return false;
    }

    for (const auto& style : metronomeStyles)
        if (style.name == trimmed)
        {
            error = "A style with that name already exists";
            return false;
        }

    MetronomeStyleData style;
    style.name = trimmed;
    style.builtIn = false;

    if (! readStereoAudioFile (clickWav, style.click, error) || style.click.empty())
    {
        if (style.click.empty())
            error = "Could not read " + clickWav.getFileName();

        return false;
    }

    if (! readStereoAudioFile (patternWav, style.bed, error))
        return false;

    const auto folder = metronomeFolderFor (getAppDir(), trimmed);
    folder.createDirectory();
    clickWav.copyFileTo (folder.getChildFile ("click.wav"));

    if (patternWav.existsAsFile())
        patternWav.copyFileTo (folder.getChildFile ("pattern.wav"));

    metronomeStyles.push_back (std::move (style));
    saveMetronomeStyles();
    juce::Logger::writeToLog ("[surface] metronome style added: " + trimmed);
    return true;
}

bool Engine::isBuiltInMetronomeStyle (const juce::String& name) const
{
    for (const auto& style : metronomeStyles)
        if (style.name == name)
            return style.builtIn;

    return false;
}

bool Engine::deleteMetronomeStyle (const juce::String& name)
{
    for (auto it = metronomeStyles.begin(); it != metronomeStyles.end(); ++it)
    {
        if (it->name != name)
            continue;

        if (it->builtIn)
            return false;

        metronomeFolderFor (getAppDir(), name).deleteRecursively();
        metronomeStyles.erase (it);
        saveMetronomeStyles();

        if (activeMetronomeStyle == name && ! metronomeStyles.empty())
            setMetronomeStyle (metronomeStyles.front().name);

        return true;
    }

    return false;
}

} // namespace surface
