#pragma once

#include "AppConfig.h"
#include "MeterProcessor.h"
#include "LanePluginSlot.h"
#include "ParallelRackProcessor.h"
#include "MeasuredAudioPlayer.h"
#include "PluginWindow.h"

#include <juce_audio_utils/juce_audio_utils.h>
#include <optional>

namespace defeedback
{
struct DeviceChoice
{
    juce::String displayName;
    juce::String inputName;
    juce::String outputName;

    bool operator== (const DeviceChoice&) const = default;
};

struct LaneStatus
{
    juce::String text;
    bool isDryFallback = false;
    bool editorAvailable = false;
    bool strengthAvailable = false;
    bool pluginMuteAvailable = false;
    bool pluginMuted = false;
    bool pluginEnabled = true;
    float strengthNormalized = 1.0f;
    float inputPeak = 0.0f;
    float outputPeak = 0.0f;
    float inputPeakRight = 0.0f, outputPeakRight = 0.0f;
    bool dereverbAvailable = false;
    bool cpuModeAvailable = false;
    bool latencyModeAvailable = false;
    float dereverbNormalized = 0.0f;
    bool highCpu = false;
    bool lowLatency = false;
    int pluginLatencySamples = 0;
};

class AudioEngine final : public juce::ChangeBroadcaster,
                          private juce::ChangeListener,
                          private juce::AsyncUpdater
{
public:
    AudioEngine();
    ~AudioEngine() override;

    juce::String initialise (const AppConfig&);
    juce::String start();
    void stop();
    bool isRunning() const noexcept { return running; }

    void setEmergencyMuted (bool);
    bool isEmergencyMuted() const noexcept { return emergencyMuted.load (std::memory_order_relaxed); }

    juce::String setLanes (const juce::Array<LaneConfig>&);
    juce::String setPluginMode (PluginMode, const juce::Array<LaneConfig>&);
    PluginMode getPluginMode() const noexcept { return pluginMode; }
    juce::Array<LaneConfig> captureLanesWithPluginState (bool preserveModeControls = false);

    juce::Array<DeviceChoice> getDeviceChoices();
    juce::Array<double> getAvailableSampleRates() const;
    juce::Array<int> getAvailableBufferSizes() const;
    juce::StringArray getInputChannelNames() const;
    juce::StringArray getOutputChannelNames() const;
    void refreshDeviceList();

    juce::String selectDevice (const DeviceChoice&);
    juce::String setSampleRate (double);
    juce::String setBufferSize (int);

    void captureDeviceSettings (AppConfig&) const;
    DeviceChoice getCurrentDeviceChoice() const;
    double getCurrentSampleRate() const;
    int getCurrentBufferSize() const;
    double getEstimatedRoundTripMilliseconds() const;
    juce::String setParallelProcessing (bool, int maximumThreads = 0, bool staggerWarmup = false);
    int getProcessingThreadCount() const { return graph.getProcessingThreadCount(); }
    bool hasDeviceWorkgroup() const { return graph.hasDeviceWorkgroup(); }
    double getCpuUsage() const { return deviceManager.getCpuUsage(); }
    int getXRunCount() const noexcept;
    int getDeviceXRunCount() const noexcept;
    juce::int64 getCallbackOverrunCount() const { return player.getOverruns(); }
    juce::int64 getMeasuredBlockCount() const { return player.getBlocks(); }
    double getPeakCallbackMilliseconds() const { return player.getPeakMilliseconds(); }
    void resetXRunCount();

    bool isPluginAvailable() const noexcept { return pluginAvailable; }
    juce::String getPluginDiagnostic() const { return pluginDiagnostic; }
    juce::Array<LaneStatus> getLaneStatuses();
    void openPluginEditor (int laneIndex);
    void restorePluginWindows();
    void setLaneStrength (int laneIndex, float normalizedValue);
    juce::String setLaneClearVoiceControl (int laneIndex, const juce::String& control, float value);
    void setLanePluginMuted (int laneIndex, bool shouldMute);
    void setLanePluginEnabled (int laneIndex, bool shouldEnable);
    void setLaneName (int laneIndex, const juce::String& name);

private:
    friend class AudioEngineIntegrationTest;
    struct LaneRuntime
    {
        juce::AudioProcessorGraph::Node::Ptr slotNode;
        LanePluginSlot* slot = nullptr;
        juce::AudioPluginInstance* plugin() const { return slot != nullptr ? slot->get() : nullptr; }
        MeterProcessor* inputMeter = nullptr;
        MeterProcessor* outputMeter = nullptr;
        juce::AudioProcessorParameter* strengthParameter = nullptr;
        juce::AudioProcessorParameter* muteParameter = nullptr;
        juce::AudioProcessorParameter* dereverbParameter = nullptr;
        juce::AudioProcessorParameter* cpuParameter = nullptr;
        juce::AudioProcessorParameter* latencyParameter = nullptr;
        juce::AudioProcessorParameter* bypassParameter = nullptr;
        std::shared_ptr<std::atomic<bool>> dryOutput;
        juce::String status;
        bool dryFallback = false;
    };

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void handleAsyncUpdate() override;
    void locatePlugin();
    void locatePlugin (PluginMode);
    struct DeviceFormat
    {
        DeviceChoice device;
        juce::BigInteger inputs, outputs;
        double rate = 0.0;
        int blockSize = 0;
        juce::AudioWorkgroup workgroup;
        bool operator== (const DeviceFormat& other) const
        {
            return device == other.device && inputs == other.inputs && outputs == other.outputs
                && juce::approximatelyEqual (rate, other.rate) && blockSize == other.blockSize
                && workgroup == other.workgroup;
        }
    };
    std::optional<DeviceFormat> getDeviceFormat() const;
    std::optional<DeviceFormat> builtFor;
    juce::String rebuildGraph();
    void preparePlayer();
    void closePluginWindows();
    void capturePluginWindowStates();
    void reopenSavedPluginWindows();
    std::unique_ptr<juce::AudioPluginInstance> createLanePlugin (LaneRuntime&, const LaneConfig&, double, int);
    static void bindPluginParameters (LaneRuntime&, juce::AudioProcessor*, PluginMode);
    static void savePluginState (LaneConfig&, juce::AudioProcessor&);
    void updateSavedPluginStates (bool preserveModeControls = false);
    int getActiveInputSpan() const;
    int getActiveOutputSpan() const;
    void configureAllChannels (juce::AudioDeviceManager::AudioDeviceSetup&) const;
    juce::String enableAllAvailableChannels();

    juce::AudioDeviceManager deviceManager;
    juce::AudioPluginFormatManager pluginFormats;
    // Must outlive the rack, which reads this flag in its final output gate.
    std::atomic<bool> emergencyMuted { false };
    ParallelRackProcessor graph { &emergencyMuted };
    MeasuredAudioPlayer player;
    struct PluginInfo
    {
        juce::PluginDescription description;
        juce::String diagnostic;
        bool available = false;
    };
    std::map<PluginMode, PluginInfo> plugins;
    juce::Array<LaneConfig> lanes;
    std::vector<LaneRuntime> laneRuntimes;
    juce::OwnedArray<PluginWindow> pluginWindows;

    bool running = false;
    PluginMode pluginMode = PluginMode::deFeedback;
    bool parallelProcessing = true;
    bool staggerPluginWarmup = false;
    int maxProcessingThreads = 0;
    bool pluginAvailable = false;
    bool suppressDeviceNotifications = false;
    int xRunBaseline = 0;
    int deviceXRunBaseline = 0;
    juce::String pluginDiagnostic;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioEngine)
};
}
