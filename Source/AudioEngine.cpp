#include "AudioEngine.h"

#include "PluginRegistration.h"
#include "ModeParameters.h"

#include <set>

namespace defeedback
{
namespace
{
// Enough to bootstrap every interface currently in scope. Once Core Audio has
// opened the device, enableAllAvailableChannels() replaces this with the exact
// channel counts reported by the driver.
constexpr int bootstrapHardwareChannels = 256;
const juce::String deFeedbackIdentifier { "AudioUnit:Effects/aufx,FbTI,jDSP" };

juce::AudioProcessor::BusesLayout laneLayout (int channels)
{
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (juce::AudioChannelSet::canonicalChannelSet (channels));
    layout.outputBuses.add (juce::AudioChannelSet::canonicalChannelSet (channels));
    return layout;
}
}

AudioEngine::AudioEngine()
{
    pluginFormats.addFormat (std::make_unique<juce::AudioUnitPluginFormat>());
    deviceManager.addChangeListener (this);
}

AudioEngine::~AudioEngine()
{
    cancelPendingUpdate();
    stop();
    closePluginWindows();
    player.setProcessor (nullptr);
    graph.clear();
    deviceManager.removeChangeListener (this);
    deviceManager.closeAudioDevice();
}

juce::String AudioEngine::initialise (const AppConfig& config)
{
    lanes = config.lanes;
    pluginMode = config.pluginMode;
    parallelProcessing = config.parallelProcessing;
    staggerPluginWarmup = config.staggerPluginWarmup;
    maxProcessingThreads = config.maxProcessingThreads;

    juce::AudioDeviceManager::AudioDeviceSetup preferred;
    preferred.inputDeviceName = config.inputDeviceName;
    preferred.outputDeviceName = config.outputDeviceName;
    preferred.sampleRate = config.sampleRate;
    preferred.bufferSize = config.bufferSize;
    configureAllChannels (preferred);

    suppressDeviceNotifications = true;
    auto error = deviceManager.initialise (bootstrapHardwareChannels,
                                           bootstrapHardwareChannels,
                                           nullptr,
                                           true,
                                           {},
                                           &preferred);
    suppressDeviceNotifications = false;

    if (error.isNotEmpty())
        return "Audio device: " + error;

    if (error = enableAllAvailableChannels(); error.isNotEmpty())
        return "Audio device channels: " + error;

    resetXRunCount();
    return rebuildGraph();
}

juce::String AudioEngine::start()
{
    if (running)
        return {};

    if (deviceManager.getCurrentAudioDevice() == nullptr)
        return "No Core Audio device is open.";

    if (! supportsSampleRate (lanes, getCurrentSampleRate()))
        return "Clear Voice Live requires 48, 96 or 192 kHz. Select a supported sample rate before starting.";

    // A normal stop detaches rendering. Re-prepare the same AU instances on
    // start, including their saved controls, workgroup and silent pre-roll.
    if (graph.needsLatencyRebuild()) setEmergencyMuted (true);
    if (! builtFor || builtFor != getDeviceFormat() || graph.needsLatencyRebuild())
    {
        if (auto error = rebuildGraph(); error.isNotEmpty())
            return error;
    }

    preparePlayer();
    deviceManager.addAudioCallback (&player);
    running = true;
    sendChangeMessage();
    return {};
}

void AudioEngine::preparePlayer()
{
    int activePluginIndex = 0;
    for (auto& runtime : laneRuntimes)
        if (runtime.slot != nullptr)
        {
            runtime.slot->setWarmupIndex (parallelProcessing && staggerPluginWarmup ? activePluginIndex : 0);
            if (runtime.plugin() != nullptr) ++activePluginIndex;
        }
    player.setProcessor (&graph);
}

void AudioEngine::stop()
{
    if (! running)
        return;

    deviceManager.removeAudioCallback (&player);
    player.setProcessor (nullptr);
    running = false;
    sendChangeMessage();
}

void AudioEngine::setEmergencyMuted (bool shouldMute)
{
    if (emergencyMuted.load (std::memory_order_relaxed) == shouldMute)
        return;

    emergencyMuted.store (shouldMute, std::memory_order_relaxed);

    sendChangeMessage();
}

juce::String AudioEngine::setLanes (const juce::Array<LaneConfig>& newLanes)
{
    if (newLanes.isEmpty()) return "At least one lane must remain in the rack.";
    if (const auto error = validateExclusiveRoutes (newLanes); error.isNotEmpty()) return error;
    for (const auto& lane : newLanes)
    {
        for (const auto& current : lanes)
            if (lane.id == current.id && lane.pluginMode != current.pluginMode && running)
                return "Stop the audio engine before changing a lane's plugin.";
        if (! lane.pluginEnabled || lane.dry) continue;
        if (! plugins.contains (lane.pluginMode) || ! plugins[lane.pluginMode].available) locatePlugin (lane.pluginMode);
        // A missing new selection must leave the existing rack intact.
        for (const auto& current : lanes)
            if (lane.id == current.id && lane.pluginMode != current.pluginMode
                && ! plugins[lane.pluginMode].available)
                return plugins[lane.pluginMode].diagnostic;
    }
    const auto wasRunning = running;
    stop();
    updateSavedPluginStates (true);
    capturePluginWindowStates();
    auto updated = newLanes;
    for (auto& lane : updated)
        for (const auto& current : lanes)
            if (lane.id == current.id)
            {
                auto fresh = current;
                fresh.selectPlugin (lane.pluginMode);
                fresh.name = lane.name;
                fresh.inputChannel = lane.inputChannel;
                fresh.outputChannel = lane.outputChannel;
                fresh.stereo = lane.stereo;
                if (lane.pluginMode == current.pluginMode)
                {
                    fresh.dry = lane.dry;
                    fresh.pluginEnabled = lane.pluginEnabled;
                }
                lane = std::move (fresh);
                break;
            }
    // Retire old nodes before changing lane order or plugin identity. Never
    // capture an old instance's state into a different lane or vendor's state.
    player.setProcessor (nullptr);
    closePluginWindows();
    graph.clear();
    laneRuntimes.clear();
    lanes = std::move (updated);
    running = wasRunning;
    return rebuildGraph();
}

juce::Array<LaneConfig> AudioEngine::captureLanesWithPluginState (bool preserveModeControls)
{
    updateSavedPluginStates (preserveModeControls);
    capturePluginWindowStates();
    return lanes;
}

juce::String AudioEngine::setPluginMode (PluginMode mode, const juce::Array<LaneConfig>& nextLanes)
{
    if (running) return "Stop the audio engine before changing plugin mode.";
    auto selected = nextLanes;
    for (auto& lane : selected) lane.selectPlugin (mode);
    const auto error = setLanes (selected);
    if (error.isEmpty()) pluginMode = mode;
    return error;
}

juce::Array<DeviceChoice> AudioEngine::getDeviceChoices()
{
    juce::Array<DeviceChoice> result;

    for (auto* type : deviceManager.getAvailableDeviceTypes())
    {
        type->scanForDevices();
        const auto inputs = type->getDeviceNames (true);
        const auto outputs = type->getDeviceNames (false);

        for (const auto& output : outputs)
        {
            if (inputs.contains (output))
                result.addIfNotAlreadyThere ({ output, output, output });
        }
    }

    const auto current = getCurrentDeviceChoice();
    if (current.inputName.isNotEmpty() && current.outputName.isNotEmpty())
        result.addIfNotAlreadyThere (current);

    return result;
}

juce::Array<double> AudioEngine::getAvailableSampleRates() const
{
    if (auto* device = deviceManager.getCurrentAudioDevice())
    {
        auto rates = device->getAvailableSampleRates();
        for (int index = rates.size(); --index >= 0;)
            if (! supportsSampleRate (lanes, rates[index]))
                rates.remove (index);
        return rates;
    }

    return {};
}

juce::Array<int> AudioEngine::getAvailableBufferSizes() const
{
    if (auto* device = deviceManager.getCurrentAudioDevice())
        return device->getAvailableBufferSizes();

    return {};
}

juce::StringArray AudioEngine::getInputChannelNames() const
{
    if (auto* device = deviceManager.getCurrentAudioDevice())
        return device->getInputChannelNames();

    return {};
}

juce::StringArray AudioEngine::getOutputChannelNames() const
{
    if (auto* device = deviceManager.getCurrentAudioDevice())
        return device->getOutputChannelNames();

    return {};
}

void AudioEngine::refreshDeviceList()
{
    for (auto* type : deviceManager.getAvailableDeviceTypes())
        type->scanForDevices();

    sendChangeMessage();
}

juce::String AudioEngine::selectDevice (const DeviceChoice& choice)
{
    auto setup = deviceManager.getAudioDeviceSetup();
    setup.inputDeviceName = choice.inputName;
    setup.outputDeviceName = choice.outputName;
    configureAllChannels (setup);

    suppressDeviceNotifications = true;
    auto error = deviceManager.setAudioDeviceSetup (setup, true);
    suppressDeviceNotifications = false;

    if (error.isNotEmpty())
        return error;

    if (error = enableAllAvailableChannels(); error.isNotEmpty())
        return error;

    resetXRunCount();
    error = rebuildGraph();
    sendChangeMessage();
    return error;
}

juce::String AudioEngine::setSampleRate (double rate)
{
    if (! supportsSampleRate (lanes, rate))
        return "Clear Voice Live requires 48, 96 or 192 kHz.";
    auto setup = deviceManager.getAudioDeviceSetup();
    setup.sampleRate = rate;

    suppressDeviceNotifications = true;
    auto error = deviceManager.setAudioDeviceSetup (setup, true);
    suppressDeviceNotifications = false;

    if (error.isNotEmpty())
        return error;

    resetXRunCount();
    error = rebuildGraph();
    sendChangeMessage();
    return error;
}

juce::String AudioEngine::setParallelProcessing (bool enabled, int maximumThreads, bool staggerWarmup)
{
    if (running) return "Stop the engine before changing parallel processing.";
    if (maximumThreads < 0 || maximumThreads > 64) return "Thread limit must be between 0 (automatic) and 64.";
    if (parallelProcessing != enabled || maxProcessingThreads != maximumThreads || staggerPluginWarmup != staggerWarmup)
        builtFor.reset();
    parallelProcessing = enabled;
    staggerPluginWarmup = staggerWarmup;
    maxProcessingThreads = maximumThreads;
    return {};
}

juce::String AudioEngine::setBufferSize (int size)
{
    auto setup = deviceManager.getAudioDeviceSetup();
    setup.bufferSize = size;

    suppressDeviceNotifications = true;
    auto error = deviceManager.setAudioDeviceSetup (setup, true);
    suppressDeviceNotifications = false;

    if (error.isNotEmpty())
        return error;

    resetXRunCount();
    error = rebuildGraph();
    sendChangeMessage();
    return error;
}

void AudioEngine::captureDeviceSettings (AppConfig& config) const
{
    auto* device = deviceManager.getCurrentAudioDevice();
    if (device == nullptr || ! device->isOpen()) return;
    const auto rate = device->getCurrentSampleRate();
    const auto size = device->getCurrentBufferSizeSamples();
    if (rate <= 0.0 || size <= 0) return;

    const auto choice = getCurrentDeviceChoice();
    config.inputDeviceName = choice.inputName;
    config.outputDeviceName = choice.outputName;
    config.sampleRate = rate;
    config.bufferSize = size;
}

DeviceChoice AudioEngine::getCurrentDeviceChoice() const
{
    const auto setup = deviceManager.getAudioDeviceSetup();
    DeviceChoice result;
    result.inputName = setup.inputDeviceName;
    result.outputName = setup.outputDeviceName;
    result.displayName = result.inputName == result.outputName
                       ? result.inputName
                       : result.inputName + " -> " + result.outputName;
    return result;
}

double AudioEngine::getCurrentSampleRate() const
{
    if (auto* device = deviceManager.getCurrentAudioDevice())
        return device->getCurrentSampleRate();

    return 0.0;
}

int AudioEngine::getCurrentBufferSize() const
{
    if (auto* device = deviceManager.getCurrentAudioDevice())
        return device->getCurrentBufferSizeSamples();

    return 0;
}

double AudioEngine::getEstimatedRoundTripMilliseconds() const
{
    if (auto* device = deviceManager.getCurrentAudioDevice())
        return (device->getCurrentSampleRate() > 0.0
                    ? 1000.0 * graph.getLatencySamples() / device->getCurrentSampleRate() : 0.0)
             + estimateRoundTripMilliseconds (device->getCurrentSampleRate(),
                                              device->getCurrentBufferSizeSamples(),
                                              device->getInputLatencyInSamples(),
                                              device->getOutputLatencyInSamples());

    return 0.0;
}

int AudioEngine::getXRunCount() const noexcept
{
    return juce::jmax (0, deviceManager.getXRunCount() - xRunBaseline);
}

int AudioEngine::getDeviceXRunCount() const noexcept
{
    if (auto* device = deviceManager.getCurrentAudioDevice())
    {
        const auto count = device->getXRunCount();
        return count < 0 ? -1 : juce::jmax (0, count - deviceXRunBaseline);
    }
    return -1;
}

void AudioEngine::resetXRunCount()
{
    xRunBaseline = deviceManager.getXRunCount();
    if (auto* device = deviceManager.getCurrentAudioDevice())
        deviceXRunBaseline = juce::jmax (0, device->getXRunCount());
    player.resetMeasurements();
    sendChangeMessage();
}

juce::Array<LaneStatus> AudioEngine::getLaneStatuses()
{
    // A plugin can change latency from its editor. Do not emit misaligned
    // samples while the message thread prepares new delay buffers.
    if (graph.needsLatencyRebuild())
    {
        setEmergencyMuted (true);
        if (running) triggerAsyncUpdate();
    }
    juce::Array<LaneStatus> result;
    result.ensureStorageAllocated (static_cast<int> (laneRuntimes.size()));
    jassert (laneRuntimes.size() <= static_cast<size_t> (lanes.size()));

    for (int index = 0; index < static_cast<int> (laneRuntimes.size()); ++index)
    {
        const auto& runtime = laneRuntimes[static_cast<size_t> (index)];
        const auto& lane = lanes.getReference (index);
        const auto pluginEnabled = lane.pluginEnabled;
        LaneStatus status;
        status.text = pluginEnabled ? runtime.status : "PLUGIN OFF - dry pass";
        status.isDryFallback = runtime.dryFallback || ! pluginEnabled;
        status.editorAvailable = pluginEnabled && runtime.plugin() != nullptr;
        status.strengthAvailable = pluginEnabled && runtime.strengthParameter != nullptr;
        status.pluginMuteAvailable = pluginEnabled && runtime.muteParameter != nullptr;
        status.pluginMuted = pluginEnabled && ! lane.dry && runtime.muteParameter != nullptr && runtime.muteParameter->getValue() >= 0.5f;
        status.pluginEnabled = pluginEnabled;
        status.strengthNormalized = runtime.strengthParameter != nullptr
                                  ? runtime.strengthParameter->getValue()
                                  : 1.0f;
        status.inputPeak = runtime.inputMeter != nullptr ? runtime.inputMeter->consumePeak() : 0.0f;
        status.outputPeak = runtime.outputMeter != nullptr ? runtime.outputMeter->consumePeak() : 0.0f;
        if (lane.stereo)
        {
            if (runtime.inputMeter) status.inputPeakRight = runtime.inputMeter->consumePeak (1);
            if (runtime.outputMeter) status.outputPeakRight = runtime.outputMeter->consumePeak (1);
        }
        status.dereverbAvailable = pluginEnabled && runtime.dereverbParameter != nullptr;
        status.cpuModeAvailable = pluginEnabled && runtime.cpuParameter != nullptr;
        status.latencyModeAvailable = pluginEnabled && runtime.latencyParameter != nullptr;
        status.dereverbNormalized = runtime.dereverbParameter != nullptr ? runtime.dereverbParameter->getValue() : 0.0f;
        status.highCpu = runtime.cpuParameter != nullptr && runtime.cpuParameter->getValue() >= 0.5f;
        status.lowLatency = runtime.latencyParameter != nullptr && runtime.latencyParameter->getValue() >= 0.5f;
        status.pluginLatencySamples = runtime.plugin() != nullptr
            ? runtime.plugin()->getLatencySamples() : 0;
        if (lane.pluginMode != PluginMode::deFeedback && pluginEnabled && ! runtime.dryFallback
            && runtime.strengthParameter != nullptr && status.strengthNormalized <= 0.0f)
        {
            status.text = "DRY - Strength is 0";
            status.isDryFallback = true;
        }
        if (lane.pluginMode == PluginMode::voiceIso && pluginEnabled && ! runtime.dryFallback
            && runtime.bypassParameter != nullptr && runtime.bypassParameter->getValue() >= 0.5f)
        {
            status.text = "DRY - plugin bypass";
            status.isDryFallback = true;
        }
        result.add (std::move (status));
    }

    return result;
}

void AudioEngine::openPluginEditor (int laneIndex)
{
    if (! juce::isPositiveAndBelow (laneIndex, static_cast<int> (laneRuntimes.size())))
        return;

    if (! juce::isPositiveAndBelow (laneIndex, lanes.size()) || ! lanes[laneIndex].pluginEnabled)
        return;

    const auto& runtime = laneRuntimes[static_cast<size_t> (laneIndex)];
    auto node = runtime.slotNode;
    if (runtime.plugin() == nullptr)
        return;

    for (auto* window : pluginWindows)
    {
        if (window->getNode() == node)
        {
            window->setVisible (true);
            window->toFront (true);
            return;
        }
    }

    auto& lane = lanes.getReference (laneIndex);
    lane.editorOpen = true;
    pluginWindows.add (new PluginWindow (
        node, *runtime.plugin(),
        pluginWindows,
        laneIndex + 1,
        lane.id,
        lane.editorWindowState,
        [this] (int laneId, const juce::String& windowState)
        {
            for (auto& item : lanes)
            {
                if (item.id == laneId)
                {
                    item.editorOpen = false;
                    item.editorWindowState = windowState;
                    break;
                }
            }

            sendChangeMessage();
        }));
}

void AudioEngine::restorePluginWindows()
{
    reopenSavedPluginWindows();
}

void AudioEngine::setLaneStrength (int laneIndex, float normalizedValue)
{
    if (! juce::isPositiveAndBelow (laneIndex, static_cast<int> (laneRuntimes.size())))
        return;

    if (auto* parameter = laneRuntimes[static_cast<size_t> (laneIndex)].strengthParameter)
    {
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, normalizedValue));
        parameter->endChangeGesture();
    }
}

void AudioEngine::setLanePluginMuted (int laneIndex, bool shouldMute)
{
    if (! juce::isPositiveAndBelow (laneIndex, static_cast<int> (laneRuntimes.size())))
        return;

    if (auto* parameter = laneRuntimes[static_cast<size_t> (laneIndex)].muteParameter)
    {
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost (shouldMute ? 1.0f : 0.0f);
        parameter->endChangeGesture();
    }
}

juce::String AudioEngine::setLaneClearVoiceControl (int laneIndex, const juce::String& control, float value)
{
    if (! juce::isPositiveAndBelow (laneIndex, static_cast<int> (laneRuntimes.size()))
        || lanes[laneIndex].pluginMode != PluginMode::clearVoice
        || ! std::isfinite (value) || value < 0.0f || value > 1.0f)
        return "Clear Voice control is unavailable or its value is outside 0-1.";
    auto& runtime = laneRuntimes[static_cast<size_t> (laneIndex)];
    auto* parameter = control == "dereverb" ? runtime.dereverbParameter
                    : control == "cpu" ? runtime.cpuParameter
                    : control == "latency" ? runtime.latencyParameter : nullptr;
    if (parameter == nullptr)
        return "The installed Clear Voice AU does not expose this control.";
    if (running && control != "dereverb")
        return "Stop the engine before changing CPU or latency mode.";
    parameter->beginChangeGesture();
    parameter->setValueNotifyingHost (control == "dereverb" ? juce::jlimit (0.0f, 1.0f, value)
                                                            : (value >= 0.5f ? 1.0f : 0.0f));
    parameter->endChangeGesture();
    if (control != "dereverb") sendChangeMessage();
    return {};
}

void AudioEngine::setLanePluginEnabled (int laneIndex, bool shouldEnable)
{
    if (! juce::isPositiveAndBelow (laneIndex, lanes.size())
        || ! juce::isPositiveAndBelow (laneIndex, static_cast<int> (laneRuntimes.size())))
        return;

    auto& lane = lanes.getReference (laneIndex);
    auto& runtime = laneRuntimes[static_cast<size_t> (laneIndex)];
    if (lane.pluginEnabled == shouldEnable)
        return;

    lane.pluginEnabled = shouldEnable;

    if (runtime.slot == nullptr || lane.dry)
    {
        sendChangeMessage();
        return;
    }

    auto& slot = *runtime.slot;
    std::unique_ptr<juce::AudioPluginInstance> instance;
    if (! shouldEnable && slot.get() != nullptr)
    {
        for (int i = pluginWindows.size(); --i >= 0;)
            if (pluginWindows[i]->getNode() == runtime.slotNode)
            {
                lane.editorOpen = true;
                lane.editorWindowState = pluginWindows[i]->captureWindowState();
                pluginWindows.remove (i);
            }

        bool wasPrepared;
        {
            const juce::ScopedLock lock (deviceManager.getAudioCallbackLock());
            wasPrepared = slot.isPrepared();
            runtime.dryOutput->store (true, std::memory_order_release);
            slot.exchange (instance);
        }
        slot.stopObserving (*instance);
        savePluginState (lane, *instance);
        bindPluginParameters (runtime, nullptr, lane.pluginMode);
        if (wasPrepared) instance->releaseResources();
    }
    else if (shouldEnable)
    {
        locatePlugin();
        bool prepared;
        double rate;
        int size;
        {
            const juce::ScopedLock lock (deviceManager.getAudioCallbackLock());
            prepared = slot.isPrepared();
            rate = prepared ? slot.getSampleRate() : getCurrentSampleRate();
            size = prepared ? slot.getBlockSize() : getCurrentBufferSize();
        }
        instance = createLanePlugin (runtime, lane, rate, size);
        if (! instance)
            builtFor.reset();
        else
        {
            if (prepared)
            {
                slot.prepareInstance (*instance, rate, size);
                instance->audioWorkgroupContextChanged (deviceManager.getDeviceAudioWorkgroup());
            }
            // A different latency uses the rack's existing mute-and-realign path.
            slot.observe (*instance);
            {
                const juce::ScopedLock lock (deviceManager.getAudioCallbackLock());
                if (slot.isPrepared() == prepared && (! prepared ||
                    (juce::approximatelyEqual (slot.getSampleRate(), rate) && slot.getBlockSize() == size)))
                {
                    slot.exchange (instance);
                    runtime.dryOutput->store (false, std::memory_order_release);
                }
            }
            if (instance)
            {
                slot.stopObserving (*instance);
                if (prepared) instance->releaseResources();
                bindPluginParameters (runtime, nullptr, lane.pluginMode);
                // The device restarted during AU creation; rebuild at its new format.
                setEmergencyMuted (true);
                rebuildGraph();
            }
            else if (lane.editorOpen) openPluginEditor (laneIndex);
        }
    }
    sendChangeMessage();
}

void AudioEngine::setLaneName (int laneIndex, const juce::String& name)
{
    if (juce::isPositiveAndBelow (laneIndex, lanes.size()))
        lanes.getReference (laneIndex).name = name;
}

void AudioEngine::changeListenerCallback (juce::ChangeBroadcaster*)
{
    if (! suppressDeviceNotifications)
        triggerAsyncUpdate();
}

void AudioEngine::handleAsyncUpdate()
{
    // The device manager also broadcasts after an explicit setup change. Its
    // delayed notification may arrive after that format has already been built.
    if (graph.needsLatencyRebuild()) setEmergencyMuted (true);
    if (running && (! builtFor || builtFor != getDeviceFormat() || graph.needsLatencyRebuild()))
        rebuildGraph();

    sendChangeMessage();
}

void AudioEngine::locatePlugin()
{
    pluginAvailable = true;
    pluginDiagnostic.clear();
    std::set<PluginMode> selected;
    const auto inputs = getActiveInputSpan();
    const auto outputs = getActiveOutputSpan();
    for (const auto& lane : lanes)
        if (lane.pluginEnabled && ! lane.dry
            && lane.fitsDevice (inputs, outputs))
            selected.insert (lane.pluginMode);
    if (selected.empty()) pluginDiagnostic = "No active plugin lanes.";
    for (const auto mode : selected)
    {
        if (! plugins.contains (mode) || ! plugins[mode].available) locatePlugin (mode);
        pluginAvailable = pluginAvailable && plugins[mode].available;
        if (pluginDiagnostic.isNotEmpty()) pluginDiagnostic += " | ";
        pluginDiagnostic += pluginModeName (mode) + ": " + plugins[mode].diagnostic;
    }
}

void AudioEngine::locatePlugin (PluginMode mode)
{
    auto& info = plugins[mode];
    info.available = false;
    info.diagnostic.clear();

    const auto registered = mode == PluginMode::deFeedback
        ? ensureDeFeedbackAudioUnitRegistered (info.diagnostic)
        : mode == PluginMode::voiceIso ? ensureVoiceIsoAudioUnitRegistered (info.diagnostic)
        : ensureClearVoiceAudioUnitRegistered (info.diagnostic);
    if (! registered)
        return;

    auto* format = pluginFormats.getFormat (0);
    if (format == nullptr)
    {
        info.diagnostic = "Audio Unit hosting format is unavailable.";
        return;
    }

    juce::OwnedArray<juce::PluginDescription> descriptions;
    const auto identifier = mode == PluginMode::deFeedback ? deFeedbackIdentifier
        : mode == PluginMode::voiceIso ? juce::String ("AudioUnit:Effects/aufx,Viso,Maze")
        : juce::String ("AudioUnit:Effects/aufx,Cv11,FabS");
    format->findAllTypesForFile (descriptions, identifier);

    for (const auto* description : descriptions)
    {
        if (mode == PluginMode::deFeedback
                ? (description->name.containsIgnoreCase ("De-Feedback")
                   || description->fileOrIdentifier.containsIgnoreCase ("FbTI"))
                : description->fileOrIdentifier == identifier)
        {
            info.description = *description;
            info.available = true;
            info.diagnostic += " Native Audio Unit " + description->version + " is ready.";
            return;
        }
    }

    info.diagnostic += " The AU could not be described by the host; lanes will pass dry.";
}

std::optional<AudioEngine::DeviceFormat> AudioEngine::getDeviceFormat() const
{
    if (auto* device = deviceManager.getCurrentAudioDevice())
        return DeviceFormat { getCurrentDeviceChoice(), device->getActiveInputChannels(),
                              device->getActiveOutputChannels(), device->getCurrentSampleRate(),
                              device->getCurrentBufferSizeSamples(), device->getWorkgroup() };
    return std::nullopt;
}

juce::String AudioEngine::rebuildGraph()
{
    builtFor.reset();
    const auto wasRunning = running;
    if (wasRunning)
        deviceManager.removeAudioCallback (&player);

    player.setProcessor (nullptr);
    updateSavedPluginStates();
    closePluginWindows();
    graph.clear();
    laneRuntimes.clear();

    const auto format = getDeviceFormat();
    if (! format)
    {
        if (wasRunning)
            running = false;
        return "No Core Audio device is open.";
    }

    const auto inputSpan = juce::jmax (1, format->inputs.getHighestBit() + 1);
    const auto outputSpan = juce::jmax (1, format->outputs.getHighestBit() + 1);
    const auto sampleRate = format->rate;
    const auto blockSize = format->blockSize;
    locatePlugin();
    graph.setPlayConfigDetails (inputSpan, outputSpan, sampleRate, blockSize);

    graph.configure (parallelProcessing, format->workgroup, maxProcessingThreads);

    juce::String firstError;
    bool missingPlugin = false;
    std::set<int> usedInputs;
    std::set<int> usedOutputs;

    for (int laneIndex = 0; laneIndex < lanes.size(); ++laneIndex)
    {
        auto& lane = lanes.getReference (laneIndex);
        LaneRuntime runtime;
        runtime.dryOutput = std::make_shared<std::atomic<bool>> (! lane.pluginEnabled || lane.dry);

        const auto width = lane.channelCount();
        if (! lane.fitsDevice (format->inputs.getHighestBit() + 1, format->outputs.getHighestBit() + 1))
        {
            runtime.status = "INVALID ROUTE";
            runtime.dryFallback = true;
            laneRuntimes.push_back (std::move (runtime));
            continue;
        }

        const auto duplicateInput = usedInputs.contains (lane.inputChannel)
                                 || (lane.stereo && usedInputs.contains (lane.inputChannel + 1));
        const auto duplicateOutput = usedOutputs.contains (lane.outputChannel)
                                  || (lane.stereo && usedOutputs.contains (lane.outputChannel + 1));
        if (duplicateInput || duplicateOutput)
        {
            runtime.status = duplicateInput ? "DUPLICATE INPUT" : "DUPLICATE OUTPUT";
            runtime.dryFallback = true;
            laneRuntimes.push_back (std::move (runtime));
            if (firstError.isEmpty())
                firstError = "Each input and output channel can be assigned to only one lane.";
            continue;
        }

        for (int ch = 0; ch < width; ++ch)
        {
            usedInputs.insert (lane.inputChannel + ch);
            usedOutputs.insert (lane.outputChannel + ch);
        }

        auto ownedGraph = std::make_unique<juce::AudioProcessorGraph>();
        auto& laneGraph = *ownedGraph;
        laneGraph.setPlayConfigDetails (width, width, sampleRate, blockSize);
        auto inputNode = laneGraph.addNode (std::make_unique<juce::AudioProcessorGraph::AudioGraphIOProcessor> (
            juce::AudioProcessorGraph::AudioGraphIOProcessor::audioInputNode));
        auto outputNode = laneGraph.addNode (std::make_unique<juce::AudioProcessorGraph::AudioGraphIOProcessor> (
            juce::AudioProcessorGraph::AudioGraphIOProcessor::audioOutputNode));

        auto inputMeter = std::make_unique<MeterProcessor> (nullptr, false, nullptr, width);
        runtime.inputMeter = inputMeter.get();
        auto inputMeterNode = laneGraph.addNode (std::move (inputMeter));

        using Node = juce::AudioProcessorGraph::Node;
        const auto connect = [&laneGraph, width] (const Node::Ptr& source, const Node::Ptr& dest, int destOffset = 0)
        {
            if (! source || ! dest) return false;
            for (int ch = 0; ch < width; ++ch)
                if (! laneGraph.addConnection ({ { source->nodeID, ch }, { dest->nodeID, ch + destOffset } }))
                    return false;
            return true;
        };

        if (! connect (inputNode, inputMeterNode))
        {
            runtime.status = "INVALID INPUT";
            runtime.dryFallback = true;
            runtime.inputMeter = nullptr;
            laneRuntimes.push_back (std::move (runtime));
            if (firstError.isEmpty())
                firstError = "One or more lane inputs could not be connected.";
            continue;
        }

        auto slot = std::make_unique<LanePluginSlot> (0, width);
        runtime.slot = slot.get();
        if (lane.pluginEnabled && ! lane.dry)
        {
            if (auto instance = createLanePlugin (runtime, lane, sampleRate, blockSize))
            {
                slot->observe (*instance);
                slot->exchange (instance);
            }
            else
            {
                runtime.dryOutput->store (true);
                missingPlugin = true;
            }
        }
        else
        {
            runtime.status = lane.dry ? "BYPASSED - dry pass" : "PLUGIN OFF - dry pass";
            runtime.dryFallback = true;
        }

        runtime.slotNode = laneGraph.addNode (std::move (slot));
        auto outputMeter = std::make_unique<MeterProcessor> (&emergencyMuted,
                                                              true,
                                                              runtime.dryOutput.get(), width);
        runtime.outputMeter = outputMeter.get();
        auto outputMeterNode = laneGraph.addNode (std::move (outputMeter));

        if (! connect (inputMeterNode, runtime.slotNode)
            || ! connect (runtime.slotNode, outputMeterNode)
            || ! connect (inputMeterNode, outputMeterNode, width)
            || ! connect (outputMeterNode, outputNode))
        {
            // Discard the entire patch if either side cannot be connected.
            runtime = {};
            runtime.status = "INVALID ROUTE";
            runtime.dryFallback = true;
            if (firstError.isEmpty())
                firstError = "One or more lane routes could not be connected.";
        }
        else
        {
            graph.addLane (std::move (ownedGraph), lane.inputChannel, lane.outputChannel, width);
        }
        laneRuntimes.push_back (std::move (runtime));
    }

    preparePlayer();

    if (wasRunning)
        deviceManager.addAudioCallback (&player);

    // Preserve the existing retry on a subsequent start for a missing AU.
    if (firstError.isEmpty() && ! missingPlugin)
        builtFor = format;
    running = wasRunning;
    reopenSavedPluginWindows();
    sendChangeMessage();
    return firstError;
}

void AudioEngine::closePluginWindows()
{
    capturePluginWindowStates();
    pluginWindows.clear();
}

void AudioEngine::capturePluginWindowStates()
{
    for (auto* window : pluginWindows)
    {
        for (auto& lane : lanes)
        {
            if (lane.id == window->getLaneId())
            {
                lane.editorOpen = true;
                lane.editorWindowState = window->captureWindowState();
                break;
            }
        }
    }
}

void AudioEngine::reopenSavedPluginWindows()
{
    for (int laneIndex = 0; laneIndex < lanes.size(); ++laneIndex)
    {
        if (lanes.getReference (laneIndex).pluginEnabled
            && lanes.getReference (laneIndex).editorOpen)
            openPluginEditor (laneIndex);
    }
}

std::unique_ptr<juce::AudioPluginInstance> AudioEngine::createLanePlugin (
    LaneRuntime& runtime, const LaneConfig& lane, double rate, int size)
{
    runtime.dryFallback = true;
    if (! supportsSampleRate (lane.pluginMode, rate))
    {
        runtime.status = "DRY - unsupported sample rate";
        return {};
    }
    const auto info = plugins.find (lane.pluginMode);
    if (info == plugins.end() || ! info->second.available)
    {
        runtime.status = "DRY - plugin unavailable";
        return {};
    }
    juce::String error;
    auto instance = pluginFormats.createPluginInstance (info->second.description, rate, size, error);
    const auto layout = laneLayout (lane.channelCount());
    if (! instance || ! instance->setBusesLayout (layout))
    {
        runtime.status = "DRY - " + (error.isNotEmpty() ? error : (lane.stereo ? "stereo layout rejected" : "mono layout rejected"));
        return {};
    }

    juce::MemoryBlock state;
    if (lane.pluginStateBase64.isNotEmpty() && state.fromBase64Encoding (lane.pluginStateBase64))
        instance->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    if (lane.modeParameterState.isNotEmpty())
        restoreModeParameters (*instance, lane.pluginMode, lane.modeParameterState);
    // Some vendors include bus configuration in their saved state. Keep the
    // patch authoritative when a lane switches between mono and stereo.
    if (instance->getBusesLayout() != layout && ! instance->setBusesLayout (layout))
    {
        runtime.status = "DRY - saved plugin state rejected the lane format";
        return {};
    }
    bindPluginParameters (runtime, instance.get(), lane.pluginMode);
    if (lane.pluginMode == PluginMode::clearVoice && lane.pluginStateBase64.isEmpty()
        && lane.modeParameterState.isEmpty())
    {
        const auto set = [] (juce::AudioProcessorParameter* p, float value)
        {
            if (p != nullptr) p->setValueNotifyingHost (value);
        };
        set (runtime.strengthParameter, 0.3f);
        set (runtime.dereverbParameter, 0.6f);
        set (runtime.cpuParameter, 0.0f);
        set (runtime.latencyParameter, 0.0f);
    }
    runtime.dryFallback = false;
    runtime.status = "PROCESSED";
    return instance;
}

void AudioEngine::bindPluginParameters (LaneRuntime& runtime, juce::AudioProcessor* processor, PluginMode mode)
{
    runtime.strengthParameter = runtime.muteParameter = runtime.bypassParameter = nullptr;
    runtime.dereverbParameter = runtime.cpuParameter = runtime.latencyParameter = nullptr;
    if (processor == nullptr) return;
    for (auto* parameter : processor->getParameters())
    {
        const auto name = parameter->getName (128).trim();

        if (mode == PluginMode::voiceIso)
        {
            // VoiceISO 1.0.6 publishes Amount (0..1 = 0..120%) and Bypass.
            // Full/Lite is private editor state; preserve its opaque AU bank.
            if (name == "Amount") runtime.strengthParameter = parameter;
            if (name == "Bypass") runtime.bypassParameter = parameter;
            continue;
        }

        if (runtime.strengthParameter == nullptr && name.containsIgnoreCase ("strength"))
            runtime.strengthParameter = parameter;

        if (runtime.muteParameter == nullptr && name.containsIgnoreCase ("mute"))
            runtime.muteParameter = parameter;

        if (mode == PluginMode::clearVoice)
        {
            // Exact published AU names: legacy Dereverb Boost and Voice Mode
            // are different parameters and must never be used for these controls.
            if (name == "Dereverb") runtime.dereverbParameter = parameter;
            if (name == "Engine") runtime.cpuParameter = parameter;
            if (name == "Latency") runtime.latencyParameter = parameter;
        }
    }
}

void AudioEngine::updateSavedPluginStates (bool /*preserveModeControls*/)
{
    const auto count = juce::jmin (lanes.size(), static_cast<int> (laneRuntimes.size()));

    for (int index = 0; index < count; ++index)
    {
        if (auto* plugin = laneRuntimes[static_cast<size_t> (index)].plugin())
            savePluginState (lanes.getReference (index), *plugin);
    }
}

void AudioEngine::savePluginState (LaneConfig& lane, juce::AudioProcessor& processor)
{
    juce::MemoryBlock state;
    processor.getStateInformation (state);
    lane.pluginStateBase64 = state.toBase64Encoding();
    lane.modeParameterState = captureModeParameters (processor, lane.pluginMode);
}

int AudioEngine::getActiveInputSpan() const
{
    if (auto* device = deviceManager.getCurrentAudioDevice())
        return juce::jmax (1, device->getActiveInputChannels().getHighestBit() + 1);

    return 1;
}

int AudioEngine::getActiveOutputSpan() const
{
    if (auto* device = deviceManager.getCurrentAudioDevice())
        return juce::jmax (1, device->getActiveOutputChannels().getHighestBit() + 1);

    return 1;
}

void AudioEngine::configureAllChannels (juce::AudioDeviceManager::AudioDeviceSetup& setup) const
{
    setup.useDefaultInputChannels = false;
    setup.useDefaultOutputChannels = false;
    setup.inputChannels.clear();
    setup.outputChannels.clear();
    setup.inputChannels.setRange (0, bootstrapHardwareChannels, true);
    setup.outputChannels.setRange (0, bootstrapHardwareChannels, true);
}

juce::String AudioEngine::enableAllAvailableChannels()
{
    auto* device = deviceManager.getCurrentAudioDevice();
    if (device == nullptr)
        return "No Core Audio device is open.";

    auto setup = deviceManager.getAudioDeviceSetup();
    setup.useDefaultInputChannels = false;
    setup.useDefaultOutputChannels = false;
    setup.inputChannels.clear();
    setup.outputChannels.clear();
    setup.inputChannels.setRange (0, device->getInputChannelNames().size(), true);
    setup.outputChannels.setRange (0, device->getOutputChannelNames().size(), true);

    const juce::ScopedValueSetter<bool> guard (suppressDeviceNotifications, true);
    return deviceManager.setAudioDeviceSetup (setup, true);
}
}
