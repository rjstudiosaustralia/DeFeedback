#include "MemoryDevice.h"
#include "../Source/MeasuredAudioPlayer.h"
#include "../Source/ParallelRackProcessor.h"
#include <cstring>
#include <iostream>
#include <numeric>

namespace defeedback
{
namespace
{
// The mock driver presents packed pointers in physical pin order. Both paths
// write every physical output. Input synthesis and route setup are outside timing.
class IoTrial
{
public:
    IoTrial (int pins, int frames, const std::vector<int>& sources,
             const std::vector<int>& destinations, bool patched)
        : device (pins), input (pins, frames), output (pins, frames),
          expectedInput (static_cast<size_t> (pins), -1)
    {
        juce::BigInteger activeInputs, activeOutputs;
        for (size_t i = 0; i < sources.size(); ++i)
        {
            activeInputs.setBit (sources[i]);
            activeOutputs.setBit (destinations[i]);
            expectedInput[static_cast<size_t> (destinations[i])] = sources[i];
        }
        if (! patched)
        {
            activeInputs.setRange (0, pins, true);
            activeOutputs.setRange (0, pins, true);
        }
        device.open (activeInputs, activeOutputs, 48000, frames);
        std::vector<int> inputIndex (static_cast<size_t> (pins), -1), outputIndex = inputIndex;
        for (int pin = 0; pin < pins; ++pin)
        {
            for (int i = 0; i < frames; ++i)
                input.setSample (pin, i, static_cast<float> (1 + pin * frames + i) / static_cast<float> (pins * frames));
            if (activeInputs[pin])
            {
                inputIndex[static_cast<size_t> (pin)] = static_cast<int> (ins.size());
                ins.push_back (input.getReadPointer (pin));
            }
            if (activeOutputs[pin])
            {
                outputIndex[static_cast<size_t> (pin)] = static_cast<int> (outs.size());
                outs.push_back (output.getWritePointer (pin));
            }
            else unused.push_back (output.getWritePointer (pin));
        }
        rack.configure (false, {});
        rack.setPlayConfigDetails (static_cast<int> (ins.size()), static_cast<int> (outs.size()), 48000, frames);
        for (size_t i = 0; i < sources.size(); ++i)
        {
            using Graph = juce::AudioProcessorGraph;
            using IO = Graph::AudioGraphIOProcessor;
            auto graph = std::make_unique<Graph>();
            graph->setPlayConfigDetails (1, 1, 48000, frames);
            auto in = graph->addNode (std::make_unique<IO> (IO::audioInputNode));
            auto out = graph->addNode (std::make_unique<IO> (IO::audioOutputNode));
            if (! graph->addConnection ({{in->nodeID, 0}, {out->nodeID, 0}}))
                throw std::runtime_error ("Cannot connect test route");
            rack.addLane (std::move (graph), inputIndex.at (static_cast<size_t> (sources[i])),
                          outputIndex.at (static_cast<size_t> (destinations[i])));
        }
        player.setProcessor (&rack);
        device.start (&player);
    }

    ~IoTrial() { device.stop(); player.setProcessor (nullptr); }

    void render()
    {
        const auto frames = input.getNumSamples();
        for (auto* pin : unused) juce::FloatVectorOperations::clear (pin, frames);
        player.audioDeviceIOCallbackWithContext (ins.data(), static_cast<int> (ins.size()),
            outs.data(), static_cast<int> (outs.size()), frames, {});
    }

    bool check (bool silence)
    {
        mute.store (silence);
        for (int pin = 0; pin < output.getNumChannels(); ++pin)
            juce::FloatVectorOperations::fill (output.getWritePointer (pin), -42.0f, output.getNumSamples());
        render();
        for (int pin = 0; pin < output.getNumChannels(); ++pin)
            for (int i = 0; i < output.getNumSamples(); ++i)
            {
                const auto source = expectedInput[static_cast<size_t> (pin)];
                const auto wanted = silence || source < 0 ? 0.0f : input.getSample (source, i);
                if (std::memcmp (output.getReadPointer (pin) + i, &wanted, sizeof (wanted)) != 0) return false;
            }
        return true;
    }

private:
    std::atomic<bool> mute { false };
    MemoryDevice device;
    juce::AudioBuffer<float> input, output;
    std::vector<int> expectedInput;
    std::vector<const float*> ins;
    std::vector<float*> outs, unused;
    ParallelRackProcessor rack { &mute };
    MeasuredAudioPlayer player;
};
}

int benchmarkPatchedChannels()
{
    std::cout << "pins,lanes,frames,routing,path,callbacks,mean_us,p50_us,p99_us,p999_us,max_us\n";
    for (int pins : { 16, 48 })
    for (int lanes : { 1, 10, pins })
    for (int frames : { 16, 32, 64 })
    for (bool scattered : { false, true })
    {
        if (scattered && lanes == pins) continue;
        std::vector<int> sources, destinations;
        for (int i = 0; i < lanes; ++i)
        {
            const auto source = ! scattered ? i : (5 * i + pins - 1) % pins;
            sources.push_back (source);
            destinations.push_back (scattered ? pins - 1 - source : i);
        }
        IoTrial full (pins, frames, sources, destinations, false);
        IoTrial compact (pins, frames, sources, destinations, true);
        for (auto* trial : { &full, &compact })
        {
            if (! trial->check (true) || ! trial->check (false))
            {
                std::cerr << "Incorrect routing or mute at " << pins << "/" << lanes << "/" << frames << '\n';
                return 1;
            }
            for (int i = 0; i < 128; ++i) trial->render();
        }
        std::array<std::vector<double>, 2> timings;
        constexpr int rounds = 32, burst = 256;
        for (auto& result : timings) result.reserve (rounds * burst);
        for (int round = 0; round < rounds; ++round)
        {
            for (int pass = 0; pass < 2; ++pass)
            {
                const auto path = static_cast<size_t> ((round + pass) % 2);
                auto& trial = path == 0 ? full : compact;
                for (int i = 0; i < burst; ++i)
                {
                    const auto start = juce::Time::getHighResolutionTicks();
                    trial.render();
                    const auto ticks = juce::Time::getHighResolutionTicks() - start;
                    timings[path].push_back (1.0e6 * juce::Time::highResolutionTicksToSeconds (ticks));
                }
            }
            juce::Thread::sleep (1);
        }
        for (size_t path = 0; path < timings.size(); ++path)
        {
            auto& result = timings[path];
            std::sort (result.begin(), result.end());
            const auto n = result.size();
            std::cout << pins << ',' << lanes << ',' << frames << ',' << (scattered ? "scattered" : "first")
                << ',' << (path == 0 ? "all" : "patched") << ',' << n << ','
                << std::accumulate (result.begin(), result.end(), 0.0) / static_cast<double> (n) << ','
                << result[n / 2] << ',' << result[n * 99 / 100] << ',' << result[n * 999 / 1000] << ','
                << result.back() << std::endl;
        }
    }
    return 0;
}
}
