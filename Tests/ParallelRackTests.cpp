#include "../Source/ParallelRackProcessor.h"
#include "../Source/LanePluginSlot.h"
#include <iostream>
#include <thread>

namespace
{
int failures = 0;
void expect (bool ok, const char* message)
{
    if (! ok) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
struct Probe
{
    std::atomic<int> active { 0 }, maximum { 0 }, calls { 0 }, reentries { 0 };
};
class TestProcessor final : public juce::AudioPluginInstance
{
public:
    TestProcessor (int samples, float gainIn, Probe& probeIn, int channels = 1)
        : AudioPluginInstance (BusesProperties().withInput ("In", juce::AudioChannelSet::canonicalChannelSet (channels), true)
                                          .withOutput ("Out", juce::AudioChannelSet::canonicalChannelSet (channels), true)),
          delaySamples (samples), gain (gainIn), probe (probeIn) { setLatencySamples (samples); }
    void fillInPluginDescription (juce::PluginDescription& d) const override { d.name = getName(); }
    const juce::String getName() const override { return "Deterministic test delay"; }
    void prepareToPlay (double, int) override { delay.setSize (getTotalNumInputChannels(), delaySamples); delay.clear(); position = 0; }
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        if (entered.exchange (true)) ++probe.reentries;
        const auto concurrent = probe.active.fetch_add (1) + 1;
        auto max = probe.maximum.load();
        while (max < concurrent && ! probe.maximum.compare_exchange_weak (max, concurrent)) {}
        // Enough deterministic work to expose actual overlap, without sleeps.
        double result = seed;
        for (int i = 0; i < 12000; ++i) result = std::sin (result + 0.001);
        seed = result;
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            {
                auto sample = buffer.getSample (ch, i) * gain;
                if (delaySamples > 0) std::swap (sample, delay.getWritePointer (ch)[position]);
                buffer.setSample (ch, i, sample);
            }
            if (++position >= delaySamples) position = 0;
        }
        ++probe.calls;
        --probe.active;
        entered.store (false);
    }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool hasEditor() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
private:
    int delaySamples, position = 0;
    float gain;
    double seed = 0.123;
    Probe& probe;
    juce::AudioBuffer<float> delay;
    std::atomic<bool> entered { false };
};

std::unique_ptr<juce::AudioProcessorGraph> makeGraph (int latency, float gain, Probe& probe,
                                                     TestProcessor** processor = nullptr, int channels = 1)
{
    using G = juce::AudioProcessorGraph;
    auto graph = std::make_unique<G>();
    graph->setPlayConfigDetails (channels, channels, 48000, 64);
    const auto in = graph->addNode (std::make_unique<G::AudioGraphIOProcessor> (G::AudioGraphIOProcessor::audioInputNode));
    auto test = std::make_unique<TestProcessor> (latency, gain, probe, channels);
    if (processor) *processor = test.get();
    const auto node = graph->addNode (std::move (test));
    const auto out = graph->addNode (std::make_unique<G::AudioGraphIOProcessor> (G::AudioGraphIOProcessor::audioOutputNode));
    for (int ch = 0; ch < channels; ++ch)
    {
        expect (graph->addConnection ({ { in->nodeID, ch }, { node->nodeID, ch } }), "test input connected");
        expect (graph->addConnection ({ { node->nodeID, ch }, { out->nodeID, ch } }), "test output connected");
    }
    return graph;
}

float inputSample (int channel, int sample) { return static_cast<float> ((channel + 1) * 10000 + sample) / 100000.0f; }

void testStereoRack (bool parallel)
{
    Probe probe;
    std::atomic<bool> muted { false };
    defeedback::ParallelRackProcessor rack (&muted);
    rack.setPlayConfigDetails (4, 4, 48000, 32);
    rack.addLane (makeGraph (7, 2.0f, probe, nullptr, 2), 0, 1, 2);
    rack.addLane (makeGraph (19, 3.0f, probe), 2, 0);
    rack.configure (parallel, {});
    rack.prepareToPlay (48000, 32);
    expect (rack.getLatencySamples() == 19, "mixed rack reports longest latency");
    juce::MidiBuffer midi;
    int elapsed = 0;
    for (int cycle = 0; cycle < 12; ++cycle)
    {
        juce::AudioBuffer<float> audio (4, cycle % 2 == 0 ? 73 : 5);
        for (int ch = 0; ch < 4; ++ch)
            for (int i = 0; i < audio.getNumSamples(); ++i)
                audio.setSample (ch, i, inputSample (ch, elapsed + i));
        muted.store (cycle == 4);
        rack.processBlock (audio, midi);
        for (int i = 0; i < audio.getNumSamples(); ++i)
            for (int ch = 0; ch < 4; ++ch)
            {
                const auto t = elapsed + i - 19;
                const float expected = muted || t < 0 || ch == 3 ? 0.0f
                    : ch == 0 ? 3.0f * inputSample (2, t) : 2.0f * inputSample (ch - 1, t);
                expect (juce::exactlyEqual (audio.getSample (ch, i), expected),
                        "crossed mono/stereo patches preserve each side, latency and final mute");
            }
        elapsed += audio.getNumSamples();
    }
    expect (probe.calls == 48 && probe.reentries == 0, "stereo AU called once per chunk for both sides");
}

std::vector<float> render (bool parallel, int blockSize, Probe& probe)
{
    std::atomic<bool> muted { false };
    defeedback::ParallelRackProcessor rack (&muted);
    rack.setPlayConfigDetails (6, 6, 48000, blockSize);
    for (int lane = 0; lane < 4; ++lane)
        rack.addLane (makeGraph (lane * 11, static_cast<float> (lane + 1), probe), lane, 3 - lane);
    rack.configure (parallel, {}, 4);
    rack.prepareToPlay (48000, blockSize);
    expect (rack.getLatencySamples() == 33, "rack reports longest plugin latency without extra block");
    expect (parallel || rack.getProcessingThreadCount() == 1, "serial creates no helper threads");
    if (parallel && juce::SystemStats::getNumPhysicalCpus() > 1)
        expect (rack.getProcessingThreadCount() > 1, "parallel starts real-time workers");
    std::vector<float> rendered;
    int elapsed = 0, chunks = 0;
    juce::MidiBuffer midi;
    for (int cycle = 0; cycle < 90; ++cycle)
    {
        const auto samples = cycle % 5 == 0 ? blockSize * 3 + 1 : cycle % 5 == 1 ? 1 : blockSize;
        juce::AudioBuffer<float> buffer (6, samples);
        for (int c = 0; c < 6; ++c)
            for (int i = 0; i < samples; ++i) buffer.setSample (c, i, inputSample (c, elapsed + i));
        muted.store (cycle >= 30 && cycle < 45);
        rack.processBlock (buffer, midi);
        for (int c = 0; c < 6; ++c)
            for (int i = 0; i < samples; ++i)
            {
                const auto value = buffer.getSample (c, i);
                const auto lane = 3 - c;
                const auto expected = muted.load() || c >= 4 || elapsed + i < 33 ? 0.0f
                    : inputSample (lane, elapsed + i - 33) * static_cast<float> (lane + 1);
                if (std::memcmp (&value, &expected, sizeof (value)) != 0) { expect (false, "aligned, sample-exact routing and final mute"); return {}; }
                rendered.push_back (value);
            }
        elapsed += samples;
        chunks += (samples + blockSize - 1) / blockSize;
    }
    expect (probe.calls.load() == chunks * 4, "every lane processed exactly once per chunk");
    expect (probe.reentries.load() == 0, "no concurrent calls to the same plugin instance");
    juce::AudioBuffer<float> empty (6, 0);
    rack.processBlock (empty, midi);
    rack.releaseResources();
    expect (rack.getProcessingThreadCount() == 1, "workers stopped on release");
    return rendered;
}
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    testStereoRack (false);
    testStereoRack (true);
    for (const auto rate : { 44100.0, 96000.0 })
    for (const int size : { 32, 64, 128, 512 })
    for (const int ordinal : { 0, 1, 8, 257 })
    {
        Probe probe;
        defeedback::LanePluginSlot slot (ordinal);
        std::unique_ptr<juce::AudioPluginInstance> instance = std::make_unique<TestProcessor> (3, 1.0f, probe);
        slot.observe (*instance);
        slot.exchange (instance);
        slot.prepareToPlay (rate, size);
        const int warmupCalls = probe.calls.load();
        expect (warmupCalls >= 0 && warmupCalls * size < rate * 0.010,
                "silent pre-roll is bounded across rack sizes and sample rates");
        if (ordinal == 0) expect (warmupCalls == 0, "ordinary mode has no pre-roll");
        if (ordinal == 1 && size < rate * 0.005) expect (warmupCalls == 1, "second AU is primed one block ahead");

        juce::AudioBuffer<float> audio (1, size);
        juce::MidiBuffer midi;
        audio.clear();
        audio.setSample (0, 0, 1.0f);
        slot.processBlock (audio, midi);
        expect (probe.calls.load() == warmupCalls + 1, "each live block invokes the prepared AU once");
        for (int i = 0; i < size; ++i)
        {
            const float expected = i == 3 ? 1.0f : 0.0f;
            expect (std::memcmp (audio.getReadPointer (0) + i, &expected, sizeof (float)) == 0,
                    "pre-roll preserves the first live impulse and its exact latency");
        }
        slot.releaseResources();
    }

    for (int blockSize : { 16, 32, 64, 128, 512 })
    {
        Probe serial, parallel;
        const auto reference = render (false, blockSize, serial);
        const auto result = render (true, blockSize, parallel);
        expect (! reference.empty() && result == reference, "parallel output is bit-identical to serial");
        expect (serial.maximum.load() == 1, "serial runs only one lane at a time");
        if (juce::SystemStats::getNumPhysicalCpus() > 1)
            expect (parallel.maximum.load() > 1, "plugin processing overlaps on multiple threads");
        std::cout << blockSize << " samples: maximum simultaneous lanes " << parallel.maximum.load() << '\n';
    }
    // Exercise the user cap without any particular audio driver or plugin.
    for (int lanes : { 1, 3, 12 })
    for (int cap : { 0, 1, 2, 6 })
    for (double rate : { 44100.0, 96000.0 })
    {
        Probe probe;
        defeedback::ParallelRackProcessor rack;
        rack.setPlayConfigDetails (lanes, lanes, rate, 128);
        for (int lane = 0; lane < lanes; ++lane)
            rack.addLane (makeGraph (0, 1.0f, probe), lane, lane);
        rack.configure (true, {}, cap);
        rack.prepareToPlay (rate, 128);
        const auto threads = rack.getProcessingThreadCount();
        expect (threads >= 1 && threads <= lanes && (cap == 0 || threads <= cap),
                "thread cap respects rack size across sample rates");
        juce::AudioBuffer<float> audio (lanes, 128);
        juce::MidiBuffer midi;
        for (int lane = 0; lane < lanes; ++lane)
            for (int sample = 0; sample < 128; ++sample)
                audio.setSample (lane, sample, inputSample (lane, sample));
        rack.processBlock (audio, midi);
        for (int lane = 0; lane < lanes; ++lane)
            for (int sample = 0; sample < 128; ++sample)
            {
                const auto actual = audio.getSample (lane, sample);
                const auto expected = inputSample (lane, sample);
                expect (std::memcmp (&actual, &expected, sizeof (actual)) == 0,
                        "thread cap preserves every routed sample");
            }
        expect (probe.calls.load() == lanes && probe.reentries.load() == 0,
                "each plugin is processed once at every tested cap");
    }
    for (int cycle = 0; cycle < 12; ++cycle)
    {
        Probe probe;
        defeedback::ParallelRackProcessor rack;
        rack.setPlayConfigDetails (1, 1, 48000, 64);
        TestProcessor* processor = nullptr;
        rack.addLane (makeGraph (0, 1.0f, probe, &processor), 0, 0);
        rack.configure (true, {});
        rack.prepareToPlay (48000, 64);
        expect (rack.getProcessingThreadCount() == 1, "one lane avoids worker overhead");
        juce::AudioBuffer<float> audio (1, 64);
        juce::MidiBuffer midi;
        audio.clear();
        rack.processBlock (audio, midi);
        processor->setLatencySamples (20);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
        for (int i = 0; i < 64; ++i) audio.setSample (0, i, 1.0f);
        rack.processBlock (audio, midi);
        expect (rack.needsLatencyRebuild() && audio.getMagnitude (0, 64) == 0.0f,
                "unexpected plugin latency silences output until rebuilt");
        rack.clear();
        for (int lane = 0; lane < 4; ++lane)
            rack.addLane (makeGraph (lane * 3, 2.0f, probe), lane, lane);
        rack.setPlayConfigDetails (4, 4, 96000, 128);
        rack.configure (cycle % 2 == 0, {}, 4);
        rack.prepareToPlay (96000, 128);
        audio.setSize (4, 128);
        for (int block = 0; block < 20; ++block)
        {
            audio.clear();
            rack.processBlock (audio, midi);
        }
        expect (! rack.needsLatencyRebuild(), "reprepare clears latency invalidation");
        expect (probe.reentries.load() == 0, "mode and sample-rate changes never overlap plugin calls");
    }
    std::cout << (failures == 0 ? "All parallel rack tests passed.\n" : "Parallel rack failures.\n");
    return failures == 0 ? 0 : 1;
}
