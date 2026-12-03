#pragma once
#include <juce_audio_devices/juce_audio_devices.h>

namespace defeedback
{
int benchmarkPatchedChannels();

// Provides in-memory audio buffers for integration tests and timing trials.
class MemoryDevice final : public juce::AudioIODevice
{
public:
    explicit MemoryDevice (int channelCount = 16) : AudioIODevice ("Offline", "Offline"), channels (channelCount) {}
    juce::StringArray getOutputChannelNames() override
    {
        juce::StringArray names;
        for (int i = 0; i < channels; ++i) names.add (juce::String (i + 1));
        return names;
    }
    juce::StringArray getInputChannelNames() override { return getOutputChannelNames(); }
    juce::Array<double> getAvailableSampleRates() override { return { 44100, 48000, 88200, 96000, 176400, 192000 }; }
    juce::Array<int> getAvailableBufferSizes() override { return { 16, 32, 64, 128, 256, 512 }; }
    int getDefaultBufferSize() override { return 64; }
    juce::String open (const juce::BigInteger& in, const juce::BigInteger& out, double sr, int bs) override
    {
        inputs = in;
        outputs = out;
        inputs.setRange (channels, juce::jmax (0, inputs.getHighestBit() + 1 - channels), false);
        outputs.setRange (channels, juce::jmax (0, outputs.getHighestBit() + 1 - channels), false);
        sampleRate = sr; blockSize = bs; opened = true; return {};
    }
    void close() override { stop(); opened = false; }
    bool isOpen() override { return opened; }
    void start (juce::AudioIODeviceCallback* c) override { callback = c; if (c) c->audioDeviceAboutToStart (this); }
    void stop() override { if (callback) callback->audioDeviceStopped(); callback = nullptr; }
    bool isPlaying() override { return callback != nullptr; }
    juce::String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return blockSize; }
    double getCurrentSampleRate() override { return sampleRate; }
    int getCurrentBitDepth() override { return 32; }
    juce::BigInteger getActiveOutputChannels() const override { return outputs; }
    juce::BigInteger getActiveInputChannels() const override { return inputs; }
    int getOutputLatencyInSamples() override { return blockSize; }
    int getInputLatencyInSamples() override { return blockSize; }
    juce::AudioIODeviceCallback* callback = nullptr;
    juce::BigInteger inputs, outputs;
    double sampleRate = 48000;
    int blockSize = 64;
    bool opened = false;
private:
    const int channels;
};
}
