#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace defeedback
{
class MeterProcessor final : public juce::AudioProcessor
{
public:
    explicit MeterProcessor (std::atomic<bool>* outputMute = nullptr,
                             bool measureAfterMute = false,
                             std::atomic<bool>* dryPass = nullptr,
                             int channels = 1);

    const juce::String getName() const override { return "Lane Meter"; }
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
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

    float consumePeak (int side = 0) noexcept { return peaks[side].exchange (0.0f); }

private:
    template <typename Sample>
    void updatePeak (const juce::AudioBuffer<Sample>&);

    template <typename Sample>
    void process (juce::AudioBuffer<Sample>&);

    const int laneChannels;
    std::atomic<float> peaks[2] {};
    std::atomic<bool>* outputMute = nullptr;
    // When present, the processed channels precede the dry channels. The graph aligns
    // their latency. OFF selects dry without rebuilding or running plugin DSP.
    std::atomic<bool>* perLaneDry = nullptr;
    bool measureAfterGate = false;
};
}
