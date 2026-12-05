#include "../Source/AudioEngine.h"
#include "../Source/ModeParameters.h"
#include "MemoryDevice.h"
#include <iostream>
#include <numeric>
#include <thread>

namespace defeedback
{
namespace
{
int failures = 0;
void expect (bool condition, const juce::String& message)
{
    if (! condition) { ++failures; std::cerr << "FAIL: " << message << std::endl; }
}
void dispatch() { juce::MessageManager::getInstance()->runDispatchLoopUntil (20); }

class MemoryDeviceType final : public juce::AudioIODeviceType
{
public:
    MemoryDeviceType() : AudioIODeviceType ("Offline") {}
    void scanForDevices() override {}
    juce::StringArray getDeviceNames (bool) const override { return { "Offline" }; }
    int getDefaultDeviceIndex (bool) const override { return 0; }
    int getIndexOfDevice (juce::AudioIODevice*, bool) const override { return 0; }
    bool hasSeparateInputsAndOutputs() const override { return false; }
    juce::AudioIODevice* createDevice (const juce::String&, const juce::String&) override { return new MemoryDevice(); }
};
}

class AudioEngineIntegrationTest
{
public:
    // Exercise identical render work in a fresh process for each leaks --atExit
    // comparison. No device callback or memory profiler touches the live rack.
    static int runMemoryTrial (const juce::String& mode)
    {
        if (mode != "dry" && mode != "short" && mode != "steady" && mode != "reload") return 2;
        AudioEngine engine;
        engine.deviceManager.addAudioDeviceType (std::make_unique<MemoryDeviceType>());
        AppConfig config;
        config.inputDeviceName = config.outputDeviceName = "Offline";
        config.parallelProcessing = config.autoStart = config.launchAtLogin = false;
        config.bufferSize = 16;
        config.lanes = { { 1, "Memory trial", 0, 0, false, {}, false, {} } };
        config.lanes.getReference (0).pluginEnabled = mode != "dry";
        if (engine.initialise (config).isNotEmpty() || engine.start().isNotEmpty()) return 1;
        dispatch();
        auto* device = dynamic_cast<MemoryDevice*> (engine.deviceManager.getCurrentAudioDevice());
        if (device == nullptr || device->callback == nullptr || device->blockSize != 16
            || engine.laneRuntimes.size() != 1
            || (engine.laneRuntimes[0].plugin() != nullptr) != (mode != "dry")) return 1;
        juce::AudioBuffer<float> input (16, 16), output (16, 16);
        juce::Random signal (817);
        for (int channel = 0; channel < 16; ++channel)
            for (int i = 0; i < 16; ++i)
                input.setSample (channel, i, 0.1f * (signal.nextFloat() - 0.5f));
        const auto blocks = mode == "steady" ? 96000 : 1600;
        for (int block = 0; block < blocks; ++block)
        {
            if (mode == "reload" && block % 100 == 0)
            {
                engine.setLanePluginEnabled (0, false);
                if (engine.laneRuntimes[0].plugin() != nullptr) return 1;
                engine.setLanePluginEnabled (0, true);
                if (engine.laneRuntimes[0].plugin() == nullptr) return 1;
            }
            device->callback->audioDeviceIOCallbackWithContext (input.getArrayOfReadPointers(), 16,
                output.getArrayOfWritePointers(), 16, 16, {});
        }
        engine.stop();
        dispatch();
        std::cout << "Completed " << blocks << " blocks in " << mode << " mode." << std::endl;
        return 0;
    }

    static int runParallelBenchmark()
    {
        class CallbackRunner final : public juce::Thread
        {
        public:
            CallbackRunner (std::function<void()> f) : Thread ("Benchmark audio callback"), function (std::move (f)) {}
            void run() override { function(); }
            std::function<void()> function;
        };
        std::cout << "rack,lanes,buffer,parallel,threads,mean_ms,p99_ms,max_ms,over_budget,blocks" << std::endl;
        const PluginMode modes[] { PluginMode::clearVoice, PluginMode::deFeedback, PluginMode::voiceIso };
        for (int rack = 0; rack < 4; ++rack)
        {
            AudioEngine engine;
            engine.deviceManager.addAudioDeviceType (std::make_unique<MemoryDeviceType>());
            AppConfig config;
            config.inputDeviceName = config.outputDeviceName = "Offline";
            config.autoStart = config.launchAtLogin = false;
            config.lanes.clear();
            for (int lane = 0; lane < 8; ++lane)
            {
                LaneConfig item;
                item.id = lane + 1;
                item.inputChannel = item.outputChannel = lane;
                item.selectPlugin (modes[rack == 3 ? lane % 3 : rack]);
                config.lanes.add (item);
            }
            expect (engine.initialise (config).isEmpty(), "initialise benchmark rack");
            dispatch();
            for (const auto& status : engine.getLaneStatuses())
                if (! status.strengthAvailable) { expect (false, "benchmark requires loaded plugins"); return 1; }
            for (int blockSize : { 64, 128, 32 })
                for (bool parallel : { false, true, true, false })
                {
                    expect (engine.setParallelProcessing (parallel).isEmpty(), "select benchmark processing mode");
                    expect (engine.setBufferSize (blockSize).isEmpty(), "select benchmark buffer");
                    expect (engine.start().isEmpty(), "start benchmark rack");
                    dispatch();
                    auto* device = dynamic_cast<MemoryDevice*> (engine.deviceManager.getCurrentAudioDevice());
                    juce::AudioBuffer<float> input (16, blockSize), output (16, blockSize);
                    juce::Random random (42);
                    for (int c = 0; c < 16; ++c)
                        for (int i = 0; i < blockSize; ++i)
                            input.setSample (c, i, (random.nextFloat() - 0.5f) * 0.05f);
                    std::vector<double> timings (1200);
                    const auto callback = [&]
                    {
                        device->callback->audioDeviceIOCallbackWithContext (input.getArrayOfReadPointers(), 16,
                            output.getArrayOfWritePointers(), 16, blockSize, {});
                    };
                    CallbackRunner runner ([&]
                    {
                        for (int i = 0; i < 800; ++i) { callback(); juce::Thread::sleep (1); }
                        for (auto& time : timings)
                        {
                            const auto before = juce::Time::getMillisecondCounterHiRes();
                            callback();
                            time = juce::Time::getMillisecondCounterHiRes() - before;
                        }
                    });
                    if (! runner.startRealtimeThread (juce::Thread::RealtimeOptions{}.withApproximateAudioProcessingTime (blockSize, 48000)))
                    { expect (false, "benchmark callback real-time priority"); engine.stop(); return 1; }
                    runner.waitForThreadToExit (-1);
                    expect (! engine.graph.needsLatencyRebuild(), "benchmark latency remains stable");
                    expect (! engine.isEmergencyMuted(), "benchmark master output is unmuted");
                    std::sort (timings.begin(), timings.end());
                    const auto mean = std::accumulate (timings.begin(), timings.end(), 0.0) / static_cast<double> (timings.size());
                    const auto deadline = 1000.0 * blockSize / 48000.0;
                    const auto misses = std::count_if (timings.begin(), timings.end(), [deadline] (double t) { return t > deadline; });
                    std::cout << (rack == 3 ? juce::String ("mixed") : pluginModeId (modes[rack]))
                        << ",8," << blockSize << ',' << (parallel ? "yes" : "no") << ','
                        << engine.getProcessingThreadCount() << ',' << mean << ',' << timings[timings.size() * 99 / 100]
                        << ',' << timings.back() << ',' << misses << ',' << timings.size() << std::endl;
                    engine.stop();
                }
        }
        return failures == 0 ? 0 : 1;
    }

    static int runMixed()
    {
        AppConfig config;
        config.maxProcessingThreads = 2;
        config.inputDeviceName = config.outputDeviceName = "Offline";
        config.autoStart = config.launchAtLogin = false;
        config.lanes.clear();
        config.lanes.add ({ 1, "Feedback", 0, 3, false, {}, false, {} });
        config.lanes.add ({ 2, "Clear", 1, 4, false, {}, false, {} });
        config.lanes.add ({ 3, "ISO", 2, 5, false, {}, false, {} });
        config.lanes.getReference (1).selectPlugin (PluginMode::clearVoice);
        config.lanes.getReference (2).selectPlugin (PluginMode::voiceIso);
        {
            AudioEngine engine;
            engine.deviceManager.addAudioDeviceType (std::make_unique<MemoryDeviceType>());
            expect (engine.initialise (config).isEmpty(), "initialise mixed rack");
            dispatch();
            auto statuses = engine.getLaneStatuses();
            expect (statuses[0].pluginMuteAvailable && ! statuses[0].dereverbAvailable,
                    "De-Feedback line exposes only its own controls");
            expect (statuses[1].dereverbAvailable && statuses[1].cpuModeAvailable && ! statuses[1].pluginMuteAvailable,
                    "Clear Voice line exposes its controls in mixed rack");
            expect (statuses[2].strengthAvailable && ! statuses[2].pluginMuteAvailable
                    && ! statuses[2].dereverbAvailable, "VoiceISO line exposes only Amount");
            if (! statuses[0].strengthAvailable || ! statuses[1].strengthAvailable || ! statuses[2].strengthAvailable)
                return 1;
            for (int i = 0; i < 3; ++i) engine.setLaneStrength (i, 0.2f + static_cast<float> (i) * 0.2f);
            expect (engine.setLaneClearVoiceControl (0, "dereverb", 0.5f).isNotEmpty(), "wrong lane rejects CV control");
            expect (engine.setLaneClearVoiceControl (1, "dereverb", 0.73f).isEmpty(), "CV control targets correct lane");
            expect (engine.setSampleRate (44100).isNotEmpty(), "mixed CV rack rejects unsupported rate");
            expect (engine.start().isEmpty(), "start all three plugins together");
            dispatch();
            expect (engine.getProcessingThreadCount() <= 2, "saved thread cap limits the worker pool");
            expect (engine.setParallelProcessing (true, 4).isNotEmpty(), "live thread-limit changes are rejected");
            engine.resetXRunCount();
            pump (engine, 200);
            expect (engine.getMeasuredBlockCount() == 200 && engine.getPeakCallbackMilliseconds() > 0.0,
                    "whole-player callback timing measures rendered blocks");
            expect (engine.getDeviceXRunCount() == -1, "unsupported driver counter remains unavailable");
            engine.resetXRunCount();
            expect (engine.getMeasuredBlockCount() == 0 && engine.getPeakCallbackMilliseconds() == 0.0
                    && engine.getCallbackOverrunCount() == 0, "reset clears timing and late-callback counters");
            auto changed = engine.captureLanesWithPluginState();
            changed.getReference (0).selectPlugin (PluginMode::voiceIso);
            expect (engine.setLanes (changed).isNotEmpty(), "running rack rejects plugin reassignment");
            for (int i = 0; i < 3; ++i) engine.setLanePluginEnabled (i, false);
            pump (engine, 100, false, false, false, true);
            engine.setEmergencyMuted (true);
            pump (engine, 100, true);
            engine.stop();
            for (int i = 0; i < 3; ++i) engine.setLanePluginEnabled (i, true);
            for (int cycle = 0; cycle < 3; ++cycle)
            {
                auto next = engine.captureLanesWithPluginState();
                next.getReference (0).selectPlugin (PluginMode::voiceIso);
                expect (engine.setLanes (next).isEmpty(), "change one plugin in mixed rack");
                dispatch();
                auto status = engine.getLaneStatuses();
                expect (std::abs (status[1].dereverbNormalized - 0.73f) < 0.001f
                        && std::abs (status[2].strengthNormalized - 0.6f) < 0.001f,
                        "unaffected plugins retain latest controls");
                next = engine.captureLanesWithPluginState();
                next.getReference (0).selectPlugin (PluginMode::deFeedback);
                expect (engine.setLanes (next).isEmpty(), "restore line's original plugin");
                dispatch();
                expect (std::abs (engine.getLaneStatuses()[0].strengthNormalized - 0.2f) < 0.001f,
                        "per-line saved plugin controls restored");
            }
            auto reordered = engine.captureLanesWithPluginState();
            reordered.swap (0, 2);
            expect (engine.setLanes (reordered).isEmpty(), "reorder mixed lanes by stable id");
            dispatch();
            expect (std::abs (engine.getLaneStatuses()[0].strengthNormalized - 0.6f) < 0.001f,
                    "reorder cannot cross-write plugin state");
            config.lanes = engine.captureLanesWithPluginState();
        }
        config = AppConfig::fromXml (*config.toXml());
        AudioEngine restored;
        restored.deviceManager.addAudioDeviceType (std::make_unique<MemoryDeviceType>());
        expect (restored.initialise (config).isEmpty(), "restart mixed rack from XML");
        dispatch();
        expect (std::abs (restored.getLaneStatuses()[0].strengthNormalized - 0.6f) < 0.001f
                && std::abs (restored.getLaneStatuses()[1].dereverbNormalized - 0.73f) < 0.001f,
                "fresh engine restores mixed plugin controls");
        config.lanes = restored.captureLanesWithPluginState();
        config.switchPluginMode (PluginMode::voiceIso);
        expect (restored.setLanes (config.lanes).isEmpty(), "apply one plugin to all lanes");
        expect (restored.setSampleRate (44100).isEmpty(), "removing CV restores other supported rates");
        std::cout << (failures == 0 ? "All mixed-plugin integration tests passed.\n" : "Mixed-plugin failures.\n");
        return failures == 0 ? 0 : 1;
    }

    static int runStereo()
    {
        AudioEngine engine;
        engine.deviceManager.addAudioDeviceType (std::make_unique<MemoryDeviceType>());
        AppConfig config;
        config.inputDeviceName = config.outputDeviceName = "Offline";
        config.lanes.clear();
        config.lanes.add ({ 1, "Mono", 2, 0, true, {}, false, {} });
        config.lanes.add ({ 2, "Stereo", 0, 1, true, {}, false, {} });
        config.staggerPluginWarmup = true;
        expect (engine.initialise (config).isEmpty(), "initialise mono rack on memory device");
        config.lanes.getReference (1).stereo = true;
        expect (engine.setLanes (config.lanes).isEmpty() && engine.start().isEmpty(), "convert existing lane to stereo");
        expect (engine.captureLanesWithPluginState()[1].stereo, "engine preserves stereo format after repatching");
        pump (engine, 40, false, false, false, true);
        engine.setEmergencyMuted (true);
        pump (engine, 20, true);
        engine.setEmergencyMuted (false);
        engine.stop();

        for (auto mode : { PluginMode::deFeedback, PluginMode::clearVoice, PluginMode::voiceIso })
        {
            auto lanes = engine.captureLanesWithPluginState();
            lanes.getReference (1).selectPlugin (mode);
            lanes.getReference (1).dry = false;
            expect (engine.setLanes (lanes).isEmpty(), "select plugin on stereo lane");
            // Switching modes restores that plugin's own bypass/enable settings.
            lanes = engine.captureLanesWithPluginState();
            lanes.getReference (1).dry = false;
            expect (engine.setLanes (lanes).isEmpty() && engine.start().isEmpty(), "start stereo AU test");
            dispatch();
            auto& runtime = engine.laneRuntimes[1];
            if (runtime.plugin() == nullptr)
            {
                expect (mode == PluginMode::voiceIso && runtime.status.contains ("stereo layout rejected"),
                        "unsupported stereo AU explicitly reports dry fallback");
                pump (engine, 40, false, false, false, true);
                std::cout << pluginModeName (mode) << ": " << runtime.status << std::endl;
            }
            else
            {
                expect (runtime.plugin()->getTotalNumInputChannels() == 2 && runtime.plugin()->getTotalNumOutputChannels() == 2,
                        "one native AU instance accepts both channels");
                pump (engine, 80);
                if (mode == PluginMode::deFeedback)
                {
                    const auto status = engine.getLaneStatuses()[1];
                    expect (status.outputPeak > 0.0f && status.outputPeakRight > 0.0f,
                            "native De-Feedback sends signal to both stereo outputs");
                }
                engine.setLaneStrength (1, 0.51f);
                engine.setLanePluginEnabled (1, false);
                pump (engine, 100, false, false, false, true);
                engine.setEmergencyMuted (true);
                pump (engine, 20, true);
                engine.setEmergencyMuted (false);
                engine.setLanePluginEnabled (1, true);
                expect (runtime.plugin() && runtime.plugin()->getTotalNumInputChannels() == 2
                     && std::abs (engine.getLaneStatuses()[1].strengthNormalized - 0.51f) < 0.01f,
                        "stereo OFF/ON restores the two-channel AU and its settings");
                std::cout << pluginModeName (mode) << ": native stereo" << std::endl;
            }
            engine.stop();
        }
        auto mono = engine.captureLanesWithPluginState();
        mono.getReference (1).stereo = false;
        mono.getReference (1).dry = true;
        expect (engine.setLanes (mono).isEmpty() && engine.start().isEmpty(), "switch stereo lane back to mono");
        pump (engine, 40, false, false, false, true);
        return failures == 0 ? 0 : 1;
    }

    static int runPassThrough (bool deFeedbackOnly = false)
    {
        AudioEngine engine;
        engine.deviceManager.addAudioDeviceType (std::make_unique<MemoryDeviceType>());
        AppConfig config;
        config.inputDeviceName = config.outputDeviceName = "Offline";
        config.autoStart = config.launchAtLogin = false;
        config.lanes = { { 1, "Pass-through", 2, 3, false, {}, false, {} } };
        AppConfig saved = config;
        saved.inputDeviceName = saved.outputDeviceName = "Previously connected interface";
        saved.sampleRate = 96000.0;
        saved.bufferSize = 128;
        engine.captureDeviceSettings (saved);
        expect (saved.inputDeviceName == "Previously connected interface"
                && saved.outputDeviceName == saved.inputDeviceName
                && saved.sampleRate == 96000.0 && saved.bufferSize == 128,
                "saving without a device retains its last working setup");
        expect (engine.initialise (config).isEmpty(), "initialise dry pass tests");
        engine.captureDeviceSettings (saved);
        expect (saved.inputDeviceName == "Offline" && saved.outputDeviceName == "Offline"
                && juce::approximatelyEqual (saved.sampleRate, config.sampleRate) && saved.bufferSize == config.bufferSize,
                "a successfully opened device supplies the saved setup");
        dispatch();
        for (auto mode : { PluginMode::deFeedback, PluginMode::clearVoice, PluginMode::voiceIso })
        {
            if (deFeedbackOnly && mode != PluginMode::deFeedback) continue;
            config.switchPluginMode (mode);
            expect (engine.setPluginMode (mode, config.lanes).isEmpty(), "select mode for OFF/BYPASS test");
            dispatch();
            expect (engine.getLaneStatuses()[0].strengthAvailable, "real plugin loaded for OFF/BYPASS test");
            if (mode == PluginMode::clearVoice)
                expect (engine.setLaneClearVoiceControl (0, "latency", 1.0f).isEmpty(), "test OFF with LOW latency compensation");
            engine.setLanePluginMuted (0, true);
            expect (engine.start().isEmpty(), "start pass-through tests");
            dispatch();
            engine.setLaneStrength (0, 0.63f);
            for (int cycle = 0; cycle < 4; ++cycle)
            {
                engine.setLanePluginEnabled (0, false);
                expect (engine.laneRuntimes[0].plugin() == nullptr,
                        "OFF releases the AU instance");
                auto status = engine.getLaneStatuses()[0];
                expect (status.isDryFallback && ! status.pluginMuted && status.text == "PLUGIN OFF - dry pass",
                        "OFF reports dry audio even if the plugin's Mute is set");
                pump (engine, 100, false, false, false, true);
                expect (engine.getLaneStatuses()[0].outputPeak > 0.0f, "OFF output meter remains live");
                engine.setEmergencyMuted (true);
                pump (engine, 40, true);
                engine.setEmergencyMuted (false);
                pump (engine, 40, false, false, false, true);
                engine.setLanePluginEnabled (0, true);
                expect (engine.laneRuntimes[0].plugin() != nullptr
                        && std::abs (engine.getLaneStatuses()[0].strengthNormalized - 0.63f) < 0.01f,
                        "ON restores the AU and its strength");
                pump (engine, 20);
            }
            engine.setLanePluginEnabled (0, false);
            engine.stop();
            expect (engine.start().isEmpty(), "restore OFF across graph reconstruction");
            dispatch();
            expect (engine.laneRuntimes[0].plugin() == nullptr, "saved OFF lane has no AU");
            pump (engine, 100, false, false, false, true);
            engine.stop();
            config.lanes = engine.captureLanesWithPluginState (true);
            config.lanes.getReference (0).pluginEnabled = true;
            config.lanes.getReference (0).dry = true;
            expect (engine.setLanes (config.lanes).isEmpty() && engine.start().isEmpty(), "BYPASS routes dry with plugin Mute retained");
            dispatch();
            pump (engine, 100, false, false, false, true);
            expect (engine.laneRuntimes[0].plugin() == nullptr, "host BYPASS has no AU");
            expect (! engine.getLaneStatuses()[0].pluginMuted, "BYPASS status does not claim plugin mute silences dry audio");
            engine.setLanePluginEnabled (0, false);
            pump (engine, 40, false, false, false, true);
            engine.setLanePluginEnabled (0, true);
            pump (engine, 40, false, false, false, true);
            engine.stop();
            config.lanes = engine.captureLanesWithPluginState (true);
            std::cout << pluginModeName (mode) << ": OFF, BYPASS, retained state, dry meters and master mute passed.\n";
        }
        // Inactive modes must not even reach AU discovery on a fresh host.
        AudioEngine isolated;
        isolated.deviceManager.addAudioDeviceType (std::make_unique<MemoryDeviceType>());
        config.staggerPluginWarmup = true;
        config.bufferSize = 32;
        config.lanes.clear();
        config.lanes.add ({ 1, "Active", 0, 1, false, {}, false, {} });
        config.lanes.add ({ 2, "Off", 1, 0, false, {}, false, {} });
        config.lanes.add ({ 3, "Dry", 2, 2, true, {}, false, {} });
        config.lanes.add ({ 4, "Second active", 3, 3, false, {}, false, {} });
        config.lanes.getReference (1).pluginMode = PluginMode::clearVoice;
        config.lanes.getReference (1).pluginEnabled = false;
        config.lanes.getReference (2).pluginMode = PluginMode::voiceIso;
        config.lanes.getReference (2).dry = true;
        expect (isolated.initialise (config).isEmpty(), "initialise sparse mixed rack");
        if (isolated.laneRuntimes.size() != 4 || isolated.laneRuntimes[0].plugin() == nullptr) return 1;
        {
            auto originalSlot = isolated.laneRuntimes[0].slotNode;
            auto* originalAu = isolated.laneRuntimes[0].plugin();
            for (int cycle = 0; cycle < 3; ++cycle)
            {
                expect (isolated.start().isEmpty(), "restart sparse mixed rack");
                isolated.deviceManager.sendChangeMessage();
                dispatch();
                expect (originalSlot == isolated.laneRuntimes[0].slotNode
                        && originalAu == isolated.laneRuntimes[0].plugin(),
                        "ordinary starts and duplicate device notifications retain the AU instance");
                if (cycle < 2) isolated.stop();
            }
        }
        expect (isolated.plugins.size() == 1 && isolated.plugins.contains (PluginMode::deFeedback),
                "unselected, OFF and dry vendor plugins are never discovered");
        expect (isolated.laneRuntimes[0].plugin() != nullptr
                && isolated.laneRuntimes[1].plugin() == nullptr && isolated.laneRuntimes[2].plugin() == nullptr,
                "only the active lane owns a plugin");
        expect (isolated.laneRuntimes[3].plugin() != nullptr, "second AU prepared with staggered warm-up");
        isolated.setLanePluginEnabled (0, false);
        isolated.setLanePluginEnabled (3, false);
        pump (isolated, 48, false, false, false, true);
        isolated.setEmergencyMuted (true);
        isolated.setLanePluginEnabled (3, true);
        auto* retained = isolated.laneRuntimes[3].plugin();
        auto* device = dynamic_cast<MemoryDevice*> (isolated.deviceManager.getCurrentAudioDevice());
        if (device == nullptr || device->callback == nullptr) return 1;
        std::atomic<bool> finish { false }, leakedAudio { false };
        std::atomic<int> callbacks { 0 };
        std::thread render ([&]
        {
            juce::AudioBuffer<float> input (16, device->blockSize), output (16, device->blockSize);
            for (int c = 0; c < 16; ++c)
                juce::FloatVectorOperations::fill (input.getWritePointer (c), 0.1f, device->blockSize);
            while (! finish.load())
            {
                device->callback->audioDeviceIOCallbackWithContext (input.getArrayOfReadPointers(), 16,
                    output.getArrayOfWritePointers(), 16, device->blockSize, {});
                if (output.getMagnitude (0, device->blockSize) > 0.0f) leakedAudio.store (true);
                ++callbacks;
                juce::Thread::sleep (1);
            }
        });
        for (int n = 0; n < 16; ++n)
        {
            isolated.setLanePluginEnabled (0, true);
            expect (isolated.laneRuntimes[0].plugin() != nullptr, "load AU during callbacks");
            juce::Thread::sleep (2);
            isolated.setLanePluginEnabled (0, false);
            expect (isolated.laneRuntimes[0].plugin() == nullptr, "release AU during callbacks");
        }
        finish.store (true);
        render.join();
        expect (callbacks.load() > 0 && ! leakedAudio.load(), "master mute holds throughout concurrent AU changes");
        expect (retained != nullptr && isolated.laneRuntimes[3].plugin() == retained, "other active AU survives live toggles");
        {
            auto oldSlot = isolated.laneRuntimes[3].slotNode;
            device->blockSize = 64;
            isolated.deviceManager.sendChangeMessage();
            dispatch();
            expect (oldSlot != isolated.laneRuntimes[3].slotNode
                    && isolated.laneRuntimes[3].slot->getBlockSize() == 64,
                    "actual device format change rebuilds the rack");
        }
        isolated.setEmergencyMuted (false);
        isolated.laneRuntimes[3].slot->setLatencySamples (isolated.laneRuntimes[3].slot->getLatencySamples() + 8);
        expect (isolated.graph.needsLatencyRebuild(), "latency change latched before stopping");
        isolated.stop();
        dispatch();
        isolated.getLaneStatuses();
        expect (isolated.isEmergencyMuted() && ! isolated.isUpdatePending(),
                "reading a stopped rack with stale latency arms mute without scheduling another rebuild");
        expect (isolated.start().isEmpty() && ! isolated.graph.needsLatencyRebuild() && isolated.isEmergencyMuted(),
                "restart realigns the rack and retains mute");
        isolated.stop();
        return failures == 0 ? 0 : 1;
    }

    static int runVoiceIso (bool editor)
    {
        AudioEngine engine;
        engine.deviceManager.addAudioDeviceType (std::make_unique<MemoryDeviceType>());
        AppConfig config;
        config.inputDeviceName = config.outputDeviceName = "Offline";
        config.autoStart = config.launchAtLogin = false;
        config.switchPluginMode (PluginMode::voiceIso);
        expect (engine.initialise (config).isEmpty(), "initialise VoiceISO on memory device");
        dispatch();
        auto status = engine.getLaneStatuses()[0];
        expect (engine.isPluginAvailable() && status.strengthAvailable && status.editorAvailable,
                "VoiceISO Amount and native editor bound");
        expect (! status.pluginMuteAvailable && ! status.cpuModeAvailable && ! status.dereverbAvailable,
                "VoiceISO does not inherit other vendors' controls");
        if (! status.strengthAvailable) return 1;
        std::cout << engine.getPluginDiagnostic() << std::endl;
        expect (std::abs (status.strengthNormalized * 120.0f - 100.0f) < 0.01f,
                "VoiceISO factory Amount maps to 100%, not full normalized range");
        if (editor)
        {
            engine.openPluginEditor (0);
            std::cout << "Offline editor QA: touch /private/tmp/voiceiso-rebuild to save and restore via other modes; touch /private/tmp/voiceiso-finish to exit." << std::endl;
            const auto deadline = juce::Time::getMillisecondCounterHiRes() + 600000.0;
            while (juce::Time::getMillisecondCounterHiRes() < deadline)
            {
                dispatch();
                const juce::File rebuild ("/private/tmp/voiceiso-rebuild"), finish ("/private/tmp/voiceiso-finish");
                if (finish.existsAsFile()) { finish.deleteFile(); break; }
                if (! rebuild.existsAsFile()) continue;
                rebuild.deleteFile();
                config.lanes = engine.captureLanesWithPluginState (true);
                juce::File ("/private/tmp/voiceiso-editor-state.txt").replaceWithText (config.lanes[0].pluginStateBase64);
                for (auto mode : { PluginMode::deFeedback, PluginMode::clearVoice, PluginMode::voiceIso })
                {
                    config.switchPluginMode (mode);
                    expect (engine.setPluginMode (mode, config.lanes).isEmpty(), "editor QA mode swap");
                    dispatch();
                    config.lanes = engine.captureLanesWithPluginState (true);
                }
                std::cout << "Saved and restored VoiceISO through both other modes." << std::endl;
            }
            return failures == 0 ? 0 : 1;
        }
        for (float amount : { 0.0f, 0.5f, 100.0f / 120.0f, 1.0f })
        {
            engine.setLaneStrength (0, amount);
            dispatch();
            expect (std::abs (engine.getLaneStatuses()[0].strengthNormalized - amount) < 0.001f,
                    "VoiceISO Amount supports complete 0..120% range");
        }
        auto* bypass = engine.laneRuntimes[0].bypassParameter;
        expect (bypass != nullptr, "VoiceISO native Bypass bound separately from Mute");
        if (! bypass) return 1;
        bypass->setValueNotifyingHost (1.0f);
        expect (engine.getLaneStatuses()[0].text == "DRY - plugin bypass", "native bypass is reported");
        expect (engine.start().isEmpty(), "start bypassed VoiceISO");
        dispatch();
        pump (engine, 100, false, false, false, true);
        engine.stop();
        engine.laneRuntimes[0].bypassParameter->setValueNotifyingHost (0.0f);
        engine.setLaneStrength (0, 0.0f);
        expect (engine.getLaneStatuses()[0].isDryFallback, "zero Amount is reported dry");
        expect (engine.start().isEmpty(), "start zero-strength VoiceISO");
        dispatch();
        pump (engine, 100, false, false, false, true);
        engine.stop();
        engine.setLaneStrength (0, 0.625f);
        expect (engine.start().isEmpty(), "start VoiceISO processing");
        dispatch();
        pump (engine, 1000, false, false, true);
        expect (engine.getLaneStatuses()[0].pluginLatencySamples == 0, "installed VoiceISO reports zero plugin latency");
        expect (engine.setPluginMode (PluginMode::deFeedback, AppConfig().lanes).isNotEmpty(),
                "running VoiceISO rejects mode switch");
        engine.setEmergencyMuted (true);
        pump (engine, 100, true);
        engine.setEmergencyMuted (false);
        engine.setLanePluginEnabled (0, false);
        pump (engine, 100, false, false, false, true);
        expect (engine.laneRuntimes[0].plugin() == nullptr, "VoiceISO OFF releases the AU");
        engine.setLanePluginEnabled (0, true);
        engine.stop();
        config.lanes = engine.captureLanesWithPluginState (true);
        config.lanes.getReference (0).name = "VoiceISO test";
        config.lanes.getReference (0).inputChannel = 2;
        config.lanes.getReference (0).outputChannel = 3;
        expect (engine.setLanes (config.lanes).isEmpty(), "VoiceISO repatch");
        dispatch();
        expect (std::abs (engine.getLaneStatuses()[0].strengthNormalized - 0.625f) < 0.001f,
                "VoiceISO repatch retains Amount");
        config.lanes = engine.captureLanesWithPluginState (true);
        for (int cycle = 0; cycle < 3; ++cycle)
            for (auto mode : { PluginMode::deFeedback, PluginMode::clearVoice, PluginMode::voiceIso })
            {
                config.switchPluginMode (mode);
                config = AppConfig::fromXml (*config.toXml());
                expect (engine.setPluginMode (mode, config.lanes).isEmpty(), "three real AU modes restore after XML restart");
                dispatch();
                if (mode == PluginMode::voiceIso)
                    expect (std::abs (engine.getLaneStatuses()[0].strengthNormalized - 0.625f) < 0.001f
                            && engine.lanes[0].inputChannel == 2 && engine.lanes[0].outputChannel == 3,
                            "VoiceISO routing and Amount retained across both other vendors");
                config.lanes = engine.captureLanesWithPluginState (true);
            }
        for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
        {
            expect (engine.setSampleRate (rate).isEmpty(), "VoiceISO rate rebuild");
            for (int buffer : { 32, 64, 128, 512 })
            {
                expect (engine.setBufferSize (buffer).isEmpty(), "VoiceISO buffer rebuild");
                expect (engine.start().isEmpty(), "VoiceISO rate/buffer start");
                dispatch();
                expect (! engine.getLaneStatuses()[0].isDryFallback, "VoiceISO rate/buffer supports mono processing");
                pump (engine, 30);
                engine.stop();
            }
        }
        engine.setSampleRate (48000);
        engine.setBufferSize (64);
        juce::Array<LaneConfig> rack;
        for (int i = 0; i < 4; ++i) rack.add ({ i + 1, "VoiceISO", i, i, false, {}, false, {} });
        for (auto& lane : rack) lane.selectPlugin (PluginMode::voiceIso);
        expect (engine.setLanes (rack).isEmpty(), "four independent VoiceISO lanes");
        engine.setLaneStrength (1, 0.25f);
        expect (std::abs (engine.getLaneStatuses()[0].strengthNormalized - 0.625f) < 0.001f,
                "changing lane 2 does not change lane 1");
        expect (engine.start().isEmpty(), "start VoiceISO rack");
        dispatch();
        pump (engine, 200);
        engine.stop();
        rack = engine.captureLanesWithPluginState (true);
        for (auto& lane : rack) lane.dry = true;
        expect (engine.setLanes (rack).isEmpty() && engine.start().isEmpty(), "host dry bypass for VoiceISO rack");
        dispatch();
        pump (engine, 100, false, false, false, true);
        engine.stop();
        std::cout << (failures == 0 ? "All VoiceISO offline integration tests passed.\n" : "VoiceISO integration failures.\n");
        return failures == 0 ? 0 : 1;
    }

    static int run (bool measureLoad)
    {
        AudioEngine engine;
        engine.deviceManager.addAudioDeviceType (std::make_unique<MemoryDeviceType>());
        AppConfig config;
        config.inputDeviceName = config.outputDeviceName = "Offline";
        config.autoStart = config.launchAtLogin = false;
        expect (engine.initialise (config).isEmpty(), "initialise legacy De-Feedback graph");
        dispatch();
        auto status = engine.getLaneStatuses()[0];
        expect (status.strengthAvailable && status.pluginMuteAvailable, "De-Feedback controls bound");
        expect (engine.start().isEmpty(), "start legacy graph");
        dispatch();
        engine.setLaneStrength (0, 0.57f);
        engine.setLanePluginMuted (0, true);
        pump (engine, 100);
        engine.setLanePluginEnabled (0, false);
        engine.stop();
        config.lanes = engine.captureLanesWithPluginState (true);
        const auto originalBank = config.lanes;
        const auto originalStatus = engine.getLaneStatuses()[0];
        std::cout << "Original De-Feedback strength=" << originalStatus.strengthNormalized << " muted=" << originalStatus.pluginMuted << " enabled=" << originalStatus.pluginEnabled << std::endl;
        config.switchPluginMode (PluginMode::clearVoice);
        expect (engine.setPluginMode (config.pluginMode, config.lanes).isEmpty(), "switch to Clear Voice");
        dispatch();
        status = engine.getLaneStatuses()[0];
        expect (status.strengthAvailable && status.dereverbAvailable && status.cpuModeAvailable
                && status.latencyModeAvailable && ! status.pluginMuteAvailable, "Clear Voice controls bound exactly");
        expect (std::abs (status.strengthNormalized - 0.3f) < 0.001f
                && std::abs (status.dereverbNormalized - 0.6f) < 0.001f
                && ! status.highCpu && ! status.lowLatency, "documented first-use preset");
        restoreModeParameters (*engine.laneRuntimes[0].plugin(), PluginMode::clearVoice, originalBank[0].modeParameterState);
        expect (std::abs (engine.getLaneStatuses()[0].strengthNormalized - 0.3f) < 0.001f, "wrong-vendor parameter snapshot rejected");
        expect (! engine.getAvailableSampleRates().contains (44100), "unsupported rates hidden");
        expect (engine.setSampleRate (44100).isNotEmpty() && std::abs (engine.getCurrentSampleRate() - 48000) < 0.01,
                "unsupported sample rate cannot alter device");
        engine.setLaneStrength (0, 0.42f);
        expect (engine.setLaneClearVoiceControl (0, "dereverb", -1).isNotEmpty()
                && engine.setLaneClearVoiceControl (0, "cpu", 2).isNotEmpty()
                && engine.setLaneClearVoiceControl (0, "unknown", 0).isNotEmpty(), "invalid Clear Voice controls rejected");
        expect (engine.setLaneClearVoiceControl (0, "dereverb", 0.73f).isEmpty(), "set Dereverb");
        expect (engine.setLaneClearVoiceControl (0, "cpu", 1).isEmpty(), "set CPU while stopped");
        expect (engine.setLaneClearVoiceControl (0, "latency", 1).isEmpty(), "set latency while stopped");
        expect (engine.start().isEmpty(), "start Clear Voice");
        dispatch();
        expect (engine.setLaneClearVoiceControl (0, "cpu", 0).isNotEmpty(), "live CPU change rejected");
        expect (engine.setLaneClearVoiceControl (0, "latency", 0).isNotEmpty(), "live latency change rejected");
        expect (engine.setPluginMode (PluginMode::deFeedback, originalBank).isNotEmpty(), "live plugin swap rejected");
        pump (engine, 1000, false, false, true);
        status = engine.getLaneStatuses()[0];
        std::cout << "Clear Voice LOW latency reports " << status.pluginLatencySamples << " samples\n";
        expect (status.pluginLatencySamples > 0, "plugin latency reported to host");
        expect (engine.getEstimatedRoundTripMilliseconds() > 2.67, "host latency includes Clear Voice delay");
        engine.setEmergencyMuted (true);
        pump (engine, 100, true);
        engine.setEmergencyMuted (false);
        engine.setLanePluginEnabled (0, false);
        pump (engine, 100, false, false, false, true);
        expect (engine.laneRuntimes[0].plugin() == nullptr, "inactive AU released");
        engine.setLanePluginEnabled (0, true);
        pump (engine, 100);
        engine.stop();
        expect (engine.setLaneClearVoiceControl (0, "cpu", 0).isEmpty(), "restore LOW CPU");
        expect (engine.setLaneClearVoiceControl (0, "latency", 0).isEmpty(), "restore ZERO latency");
        auto clearBank = engine.captureLanesWithPluginState();
        auto patch = clearBank;
        patch.getReference (0).inputChannel = 2;
        patch.getReference (0).outputChannel = 3;
        expect (engine.setLanes (patch).isEmpty(), "repatch Clear Voice");
        dispatch();
        status = engine.getLaneStatuses()[0];
        expect (std::abs (status.strengthNormalized - 0.42f) < 0.001f
                && std::abs (status.dereverbNormalized - 0.73f) < 0.001f, "routing rebuild preserves controls");
        clearBank = engine.captureLanesWithPluginState();
        for (int cycle = 0; cycle < 8; ++cycle)
        {
            expect (engine.setPluginMode (PluginMode::deFeedback, originalBank).isEmpty(), "restore De-Feedback");
            dispatch();
            status = engine.getLaneStatuses()[0];
            std::cout << "Restored De-Feedback strength=" << status.strengthNormalized << " muted=" << status.pluginMuted << " enabled=" << status.pluginEnabled << std::endl;
            expect (std::abs (status.strengthNormalized - originalStatus.strengthNormalized) < 0.001f
                    && status.pluginMuted == originalStatus.pluginMuted && status.pluginEnabled == originalStatus.pluginEnabled, "De-Feedback controls/activity restored exactly");
            expect (engine.setPluginMode (PluginMode::clearVoice, clearBank).isEmpty(), "restore Clear Voice");
            dispatch();
            status = engine.getLaneStatuses()[0];
            expect (std::abs (status.dereverbNormalized - 0.73f) < 0.001f, "Clear Voice roundtrip control");
        }
        for (double rate : { 48000.0, 96000.0, 192000.0 })
        {
            expect (engine.setSampleRate (rate).isEmpty(), "supported rate rebuild");
            for (int buffer : { 32, 64, 128, 512 })
            {
                expect (engine.setBufferSize (buffer).isEmpty(), "buffer rebuild");
                expect (engine.start().isEmpty(), "start at supported rate/buffer");
                dispatch();
                pump (engine, 200);
                engine.stop();
            }
        }
        // Exercise a realistic rack and measure callback time, after model warmup.
        engine.setSampleRate (48000);
        engine.setBufferSize (64);
        juce::Array<LaneConfig> rack;
        for (int i = 0; i < 16; ++i) rack.add ({ i + 1, "Test", i, i, false, {}, false, {} });
        for (auto& lane : rack) lane.selectPlugin (PluginMode::clearVoice);
        expect (engine.setLanes (rack).isEmpty(), "16 independent mono instances");
        expect (engine.start().isEmpty(), "start 16-lane rack");
        dispatch();
        if (measureLoad)
        {
            pump (engine, 1000, false, false, true);
            pump (engine, 2000, false, true);
            for (int active : { 8, 4 })
            {
                for (int lane = 0; lane < 16; ++lane) engine.setLanePluginEnabled (lane, lane < active);
                pump (engine, 1000, false, true);
            }
        }
        engine.stop();
        engine.setBufferSize (128);
        for (int lane = 0; lane < 16; ++lane) engine.setLanePluginEnabled (lane, true);
        expect (engine.start().isEmpty(), "16 lanes at 128 samples");
        dispatch();
        if (measureLoad)
        {
            pump (engine, 1000, false, false, true);
            pump (engine, 2000, false, true);
        }
        engine.setEmergencyMuted (true);
        pump (engine, 100, true);
        engine.stop();
        // Dry bypass remains input->output, distinct from plugin off / master mute.
        rack = engine.captureLanesWithPluginState();
        for (auto& lane : rack) lane.dry = true;
        expect (engine.setLanes (rack).isEmpty(), "dry bypass routing");
        engine.setEmergencyMuted (false);
        expect (engine.start().isEmpty(), "start dry rack");
        dispatch();
        pump (engine, 100, false, false, false, true);
        engine.stop();
        std::cout << (failures == 0 ? "All offline audio integration tests passed.\n" : "Audio integration failures.\n");
        return failures == 0 ? 0 : 1;
    }
private:
    static void pump (AudioEngine& engine, int blocks, bool silent = false,
                      bool benchmark = false, bool warmup = false, bool dry = false)
    {
        auto* device = dynamic_cast<MemoryDevice*> (engine.deviceManager.getCurrentAudioDevice());
        expect (device != nullptr && device->callback != nullptr, "memory device active");
        if (! device || ! device->callback) return;
        juce::AudioBuffer<float> input (16, device->blockSize), output (16, device->blockSize);
        const auto delay = engine.graph.getLatencySamples();
        juce::AudioBuffer<float> history (16, delay + device->blockSize);
        history.clear();
        juce::Random random (42);
        std::vector<double> timings;
        timings.reserve (static_cast<size_t> (blocks));
        double inputEnergy = 0.0, outputEnergy = 0.0;
        for (int block = 0; block < blocks; ++block)
        {
            for (int c = 0; c < 16; ++c)
                for (int i = 0; i < device->blockSize; ++i)
                    input.setSample (c, i, (random.nextFloat() - 0.5f) * 0.2f);
            for (int c = 0; c < 16; ++c)
                for (int i = 0; i < device->blockSize; ++i)
                    history.setSample (c, (block * device->blockSize + i) % history.getNumSamples(), input.getSample (c, i));
            const auto start = juce::Time::getMillisecondCounterHiRes();
            device->callback->audioDeviceIOCallbackWithContext (input.getArrayOfReadPointers(), 16,
                output.getArrayOfWritePointers(), 16, device->blockSize, {});
            timings.push_back (juce::Time::getMillisecondCounterHiRes() - start);
            for (int c = 0; c < 16; ++c)
                for (int i = 0; i < device->blockSize; ++i)
                {
                    const auto value = output.getSample (c, i);
                    if (! std::isfinite (value) || std::abs (value) > 10.0f) { expect (false, "finite bounded output"); return; }
                    if (silent && value != 0.0f) { expect (false, "output is hard-muted"); return; }
                    if (dry && block * device->blockSize + i >= delay)
                    {
                        float expected = 0.0f;
                        for (const auto& lane : engine.lanes)
                            if (lane.usesChannel (c, false))
                                expected = history.getSample (lane.inputChannel + (c - lane.outputChannel),
                                    (block * device->blockSize + i - delay) % history.getNumSamples());
                        if (std::memcmp (&value, &expected, sizeof (value)) != 0) { expect (false, "dry pass is sample exact at routed outputs; unused outputs silent"); return; }
                    }
                }
            if (warmup && block > blocks / 2)
                for (const auto& lane : engine.lanes)
                    if (lane.pluginEnabled && ! lane.dry)
                        for (int i = 0; i < device->blockSize; ++i)
                        {
                            inputEnergy += std::pow (input.getSample (lane.inputChannel, i), 2);
                            outputEnergy += std::pow (output.getSample (lane.outputChannel, i), 2);
                        }
            if (warmup) juce::Thread::sleep (1);
        }
        if (warmup && inputEnergy > 0.0)
        {
            std::cout << "Noise output/input energy ratio: " << outputEnergy / inputEnergy << std::endl;
            expect (outputEnergy / inputEnergy < 0.95, "plugin reduces noise after model warmup");
        }
        expect (! engine.graph.needsLatencyRebuild(), "plugin latency remains stable while processing");
        if (benchmark)
        {
            std::sort (timings.begin(), timings.end());
            const auto average = std::accumulate (timings.begin(), timings.end(), 0.0) / blocks;
            std::cout << std::count_if (engine.lanes.begin(), engine.lanes.end(), [] (const auto& lane) { return lane.pluginEnabled; })
                << " active lanes, " << device->sampleRate << " Hz / " << device->blockSize << ", LOW CPU / ZERO: mean " << average
                << " ms, p99 " << timings[static_cast<size_t> (blocks * 99 / 100)]
                << " ms, max " << timings.back() << " ms; deadline " << 1000.0 * device->blockSize / device->sampleRate << " ms\n";
        }
    }
};
}
class OfflineEditorApp final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "VoiceISO Offline QA"; }
    const juce::String getApplicationVersion() override { return "1"; }
    void initialise (const juce::String&) override
    {
        juce::Timer::callAfterDelay (100, [this]
        {
            setApplicationReturnValue (defeedback::AudioEngineIntegrationTest::runVoiceIso (true));
            quit();
        });
    }
    void shutdown() override {}
};

int main (int argc, char** argv)
{
    if ((argc > 1 && juce::String (argv[1]) == "--voiceiso-editor")
        || juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFileName() == "VoiceISO Offline QA")
    {
        juce::JUCEApplicationBase::createInstance = []() -> juce::JUCEApplicationBase* { return new OfflineEditorApp(); };
        return juce::JUCEApplicationBase::main (argc, const_cast<const char**> (argv));
    }
    juce::ScopedJuceInitialiser_GUI initialiser;
    if (argc == 3 && juce::String (argv[1]) == "--memory-trial")
        return defeedback::AudioEngineIntegrationTest::runMemoryTrial (argv[2]);
    if (argc > 1 && juce::String (argv[1]) == "--patched-io-benchmark")
        return defeedback::benchmarkPatchedChannels();
    if (argc > 1 && juce::String (argv[1]) == "--parallel-benchmark")
        return defeedback::AudioEngineIntegrationTest::runParallelBenchmark();
    if (argc > 1 && juce::String (argv[1]) == "--stereo")
        return defeedback::AudioEngineIntegrationTest::runStereo();
    if (argc > 1 && juce::String (argv[1]) == "--mixed")
        return defeedback::AudioEngineIntegrationTest::runMixed();
    if (argc > 1 && juce::String (argv[1]) == "--pass-through-defeedback")
        return defeedback::AudioEngineIntegrationTest::runPassThrough (true);
    if (argc > 1 && juce::String (argv[1]) == "--pass-through")
        return defeedback::AudioEngineIntegrationTest::runPassThrough();
    if (argc > 1 && juce::String (argv[1]).startsWith ("--voiceiso"))
        return defeedback::AudioEngineIntegrationTest::runVoiceIso (juce::String (argv[1]) == "--voiceiso-editor");
    const auto measureLoad = argc < 2 || juce::String (argv[1]) != "--functional";
    return defeedback::AudioEngineIntegrationTest::run (measureLoad);
}
