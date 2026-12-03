#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace defeedback
{
// The graph keeps this mono node (and its latency-compensated dry connection)
// while the message thread removes or restores the actual Audio Unit.
class LanePluginSlot final : public juce::AudioProcessor,
                             private juce::AudioProcessorListener
{
public:
    using Instance = juce::AudioPluginInstance;
    LanePluginSlot() : AudioProcessor (BusesProperties()
        .withInput ("Input", juce::AudioChannelSet::mono(), true)
        .withOutput ("Output", juce::AudioChannelSet::mono(), true)) {}

    ~LanePluginSlot() override
    {
        if (instance) instance->removeListener (this);
    }

    // Ownership changes only between whole callbacks. All setup, editor
    // management, serialization and destruction happen on the message thread.
    void exchange (std::unique_ptr<Instance>& other) noexcept { instance.swap (other); }
    Instance* get() const noexcept { return instance.get(); }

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
    static void prepareInstance (Instance& next, double rate, int size)
    {
        next.setRateAndBufferSizeDetails (rate, size);
        next.prepareToPlay (rate, size);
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
    bool prepared = false;
};
}
