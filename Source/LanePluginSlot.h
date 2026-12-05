#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace defeedback
{
// The graph keeps this node (and its latency-compensated dry connection)
// while the message thread removes or restores the actual Audio Unit.
class LanePluginSlot final : public juce::AudioProcessor,
                             private juce::AudioProcessorListener
{
public:
    using Instance = juce::AudioPluginInstance;
    explicit LanePluginSlot (int index, int channels = 1) : AudioProcessor (BusesProperties()
        .withInput ("Input", juce::AudioChannelSet::canonicalChannelSet (channels), true)
        .withOutput ("Output", juce::AudioChannelSet::canonicalChannelSet (channels), true)), warmupIndex (index) {}

    ~LanePluginSlot() override
    {
        if (instance) instance->removeListener (this);
    }

    // Ownership changes only between whole callbacks. All setup, editor
    // management, serialization and destruction happen on the message thread.
    void exchange (std::unique_ptr<Instance>& other) noexcept { instance.swap (other); }
    Instance* get() const noexcept { return instance.get(); }
    // Updated while detached, before the next device preparation.
    void setWarmupIndex (int index) noexcept { warmupIndex = index; }

    void observe (Instance& next)
    {
        next.addListener (this);
        setLatencySamples (next.getLatencySamples());
    }
    void stopObserving (Instance& old) { old.removeListener (this); }

    void prepareToPlay (double rate, int size) override
    {
        prepared = true;
        if (instance)
        {
            prepareInstance (*instance, rate, size);
            setLatencySamples (instance->getLatencySamples());
        }
    }
    void prepareInstance (Instance& next, double rate, int size) const
    {
        next.setRateAndBufferSizeDetails (rate, size);
        next.prepareToPlay (rate, size);
        if (warmupIndex == 0 || size <= 0 || rate <= 0.0) return;

        // Give periodic AU workloads different starting phases, before the AU
        // receives its first live sample. Bound warm-up to 10 ms per instance
        // even on large racks. The outputs of these silent blocks are discarded.
        const auto phaseCount = juce::jmax (1, static_cast<int> (0.010 * rate / size));
        const int blocks = warmupIndex % phaseCount;
        if (blocks == 0) return;
        juce::ScopedNoDenormals noDenormals;
        juce::AudioBuffer<float> silence (next.getTotalNumInputChannels(), size);
        juce::MidiBuffer midi;
        for (int i = 0; i < blocks; ++i)
        {
            silence.clear();
            midi.clear();
            next.processBlock (silence, midi);
        }
    }
    void releaseResources() override
    {
        if (prepared && instance) instance->releaseResources();
        prepared = false;
    }
    bool isPrepared() const noexcept { return prepared; }

    void audioWorkgroupContextChanged (const juce::AudioWorkgroup& group) override
    {
        if (instance) instance->audioWorkgroupContextChanged (group);
    }
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        if (! instance) return;
        instance->setPlayHead (getPlayHead());
        const juce::ScopedLock lock (instance->getCallbackLock());
        if (instance->isSuspended()) buffer.clear();
        else instance->processBlock (buffer, midi);
        instance->setPlayHead (nullptr);
    }

    const juce::String getName() const override { return "Lane plugin"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool hasEditor() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

private:
    void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
    void audioProcessorChanged (juce::AudioProcessor* processor, const ChangeDetails& details) override
    {
        if (details.latencyChanged) setLatencySamples (processor->getLatencySamples());
    }

    std::unique_ptr<Instance> instance;
    int warmupIndex;
    bool prepared = false;
};
}
