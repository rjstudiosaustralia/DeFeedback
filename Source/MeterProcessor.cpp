#include "MeterProcessor.h"

namespace defeedback
{
MeterProcessor::MeterProcessor (std::atomic<bool>* muteFlag,
                                bool measureAfterMute,
                                std::atomic<bool>* dryPass,
                                int channels)
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::canonicalChannelSet (dryPass ? 2 * channels : channels), true)
                          .withOutput ("Output", juce::AudioChannelSet::canonicalChannelSet (channels), true)),
      laneChannels (channels), outputMute (muteFlag),
      perLaneDry (dryPass),
      measureAfterGate (measureAfterMute)
{
}

bool MeterProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet() == juce::AudioChannelSet::canonicalChannelSet (perLaneDry ? 2 * laneChannels : laneChannels)
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::canonicalChannelSet (laneChannels);
}

template <typename Sample>
void MeterProcessor::updatePeak (const juce::AudioBuffer<Sample>& buffer)
{
    if (buffer.getNumChannels() == 0 || buffer.getNumSamples() == 0)
        return;

    for (int ch = 0; ch < laneChannels; ++ch)
    {
        const auto value = static_cast<float> (buffer.getMagnitude (ch, 0, buffer.getNumSamples()));
        auto& peak = peaks[ch];
        auto previous = peak.load (std::memory_order_relaxed);
        while (value > previous && ! peak.compare_exchange_weak (previous, value, std::memory_order_relaxed)) {}
    }
}

template <typename Sample>
void MeterProcessor::process (juce::AudioBuffer<Sample>& buffer)
{
    if (perLaneDry != nullptr && perLaneDry->load (std::memory_order_acquire))
        for (int ch = 0; ch < laneChannels; ++ch)
            buffer.copyFrom (ch, 0, buffer, ch + laneChannels, 0, buffer.getNumSamples());
    if (! measureAfterGate)
        updatePeak (buffer);

    if (outputMute != nullptr && outputMute->load (std::memory_order_relaxed))
        buffer.clear();

    if (measureAfterGate)
        updatePeak (buffer);
}

void MeterProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) { process (buffer); }
void MeterProcessor::processBlock (juce::AudioBuffer<double>& buffer, juce::MidiBuffer&) { process (buffer); }
}
