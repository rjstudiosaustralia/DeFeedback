#include "ParallelRackProcessor.h"

#if JUCE_MAC
 #include <mach/mach.h>
 #include <mach/semaphore.h>
 #include <mach/sync_policy.h>
 #include <sys/sysctl.h>
#endif

namespace defeedback
{
namespace
{
// Mach semaphores are allocated during setup; signaling/waiting requires no
// application mutex, allocation or polling loop. Each worker has one producer
// and one consumer on each event, and acknowledges every dispatched cycle.
class AudioEvent
{
public:
   #if JUCE_MAC
    AudioEvent() { valid = semaphore_create (mach_task_self(), &event, SYNC_POLICY_FIFO, 0) == KERN_SUCCESS; }
    ~AudioEvent() { if (valid) semaphore_destroy (mach_task_self(), event); }
    bool isValid() const { return valid; }
    void signal() { const auto r = semaphore_signal (event); juce::ignoreUnused (r); jassert (r == KERN_SUCCESS); }
    void wait()
    {
        kern_return_t result;
        do { result = semaphore_wait (event); } while (result == KERN_ABORTED);
        jassert (result == KERN_SUCCESS);
    }
   private:
    semaphore_t event {};
    bool valid = false;
   #else
    bool isValid() const { return true; }
    void signal() { event.signal(); }
    void wait() { event.wait(); }
   private:
    juce::WaitableEvent event;
   #endif
};

int hardwareThreadLimit()
{
   #if JUCE_MAC
    const auto readCount = [] (const char* name)
    {
        int count = 0;
        size_t bytes = sizeof (count);
        return sysctlbyname (name, &count, &bytes, nullptr, 0) == 0 ? count : 0;
    };
    // Level zero is the fastest tier. Some CPUs also have a second
    // performance tier before the efficiency cores. Enumerate during setup.
    const auto fastest = readCount ("hw.perflevel0.physicalcpu");
    if (fastest > 0)
    {
        int count = fastest;
        const auto levels = readCount ("hw.nperflevels");
        for (int level = 1; level < levels; ++level)
        {
            const auto prefix = "hw.perflevel" + juce::String (level);
            char name[64] {};
            size_t bytes = sizeof (name);
            if (sysctlbyname ((prefix + ".name").toRawUTF8(), name, &bytes, nullptr, 0) == 0
                && juce::String::fromUTF8 (name, static_cast<int> (bytes)).equalsIgnoreCase ("Performance"))
                count += readCount ((prefix + ".physicalcpu").toRawUTF8());
        }
        return count;
    }
   #endif
    return juce::jmax (1, juce::SystemStats::getNumPhysicalCpus());
}
}

struct ParallelRackProcessor::Lane : private juce::AudioProcessorListener
{
    explicit Lane (std::atomic<bool>& invalidated) : latencyInvalidated (invalidated) {}
    ~Lane() override { stopWatchingLatency(); }

    void watchLatency()
    {
        stopWatchingLatency();
        for (const auto& node : graph->getNodes())
            watchedProcessors.emplace_back (node->getProcessor(), node->getProcessor()->getLatencySamples());
        watchedProcessors.emplace_back (graph.get(), graph->getLatencySamples());
        for (const auto& entry : watchedProcessors) entry.first->addListener (this);
    }

    void stopWatchingLatency()
    {
        for (const auto& entry : watchedProcessors) entry.first->removeListener (this);
        watchedProcessors.clear();
    }

    std::unique_ptr<juce::AudioProcessorGraph> graph;
    int input = 0, output = 0, channels = 1, graphLatency = 0, delayPosition = 0;
    juce::AudioBuffer<float> buffer;
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> alignmentDelay;

private:
    void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
    void audioProcessorChanged (juce::AudioProcessor* processor, const ChangeDetails& details) override
    {
        if (details.latencyChanged)
            for (const auto& entry : watchedProcessors)
                if (entry.first == processor && entry.second != processor->getLatencySamples())
                    latencyInvalidated.store (true, std::memory_order_release);
    }
    std::atomic<bool>& latencyInvalidated;
    std::vector<std::pair<juce::AudioProcessor*, int>> watchedProcessors;
};

class ParallelRackProcessor::Worker final : private juce::Thread
{
public:
    explicit Worker (ParallelRackProcessor& processor, int index)
        : Thread ("DeFeedback audio " + juce::String (index)), owner (processor) {}

    bool start (int blockSize, double sampleRate)
    {
        return ready.isValid() && done.isValid()
            && startRealtimeThread (RealtimeOptions{}.withApproximateAudioProcessingTime (blockSize, sampleRate));
    }

    ~Worker() override
    {
        signalThreadShouldExit();
        if (isThreadRunning())
        {
            ready.signal();
            // Only on teardown, after the device callback has been detached.
            stopThread (-1);
        }
    }

    void dispatch()
    {
        cycleReady.store (true, std::memory_order_release);
        ready.signal();
    }
    void joinCycle()
    {
        done.wait();
        // Publish all lane output writes before the callback reads them.
        const auto completed = cycleDone.exchange (false, std::memory_order_acquire);
        juce::ignoreUnused (completed);
        jassert (completed);
    }

private:
    void run() override
    {
        juce::ScopedNoDenormals noDenormals;
        // The retained group outlives its token; both are destroyed on this
        // worker, never on the audio or UI thread.
        juce::AudioWorkgroup joinedGroup;
        juce::WorkgroupToken token;
        for (;;)
        {
            ready.wait();
            if (threadShouldExit()) break;
            if (! cycleReady.exchange (false, std::memory_order_acquire)) continue;
            if (joinedGroup != owner.workgroup)
            {
                token.reset();
                joinedGroup = owner.workgroup;
                joinedGroup.join (token);
            }
            owner.runAvailableLanes();
            cycleDone.store (true, std::memory_order_release);
            done.signal();
        }
    }

    ParallelRackProcessor& owner;
    AudioEvent ready, done;
    std::atomic<bool> cycleReady { false }, cycleDone { false };
};

ParallelRackProcessor::ParallelRackProcessor (std::atomic<bool>* mute)
    : AudioProcessor (BusesProperties().withInput ("Inputs", juce::AudioChannelSet::mono(), true)
                                      .withOutput ("Outputs", juce::AudioChannelSet::mono(), true)),
      outputMute (mute)
{
}

ParallelRackProcessor::~ParallelRackProcessor() { clear(); }

void ParallelRackProcessor::clear()
{
    releaseResources();
    laneGraphs.clear();
    setLatencySamples (0);
}

void ParallelRackProcessor::addLane (std::unique_ptr<juce::AudioProcessorGraph> graph, int input, int output, int channels)
{
    jassert (preparedBlockSize == 0);
    auto lane = std::make_unique<Lane> (latencyInvalidated);
    lane->graph = std::move (graph);
    jassert (channels == 1 || channels == 2);
    lane->channels = channels;
    lane->input = input;
    lane->output = output;
    laneGraphs.push_back (std::move (lane));
}

void ParallelRackProcessor::configure (bool parallel, const juce::AudioWorkgroup& group, int maximumThreads)
{
    jassert (preparedBlockSize == 0);
    parallelEnabled = parallel;
    requestedThreads = maximumThreads;
    workgroup = group;
    deviceWorkgroupActive.store (static_cast<bool> (group));
}

int ParallelRackProcessor::parallelThreadLimit() const
{
    auto count = juce::jmin (static_cast<int> (laneGraphs.size()), hardwareThreadLimit());
    if (requestedThreads > 0) count = juce::jmin (count, requestedThreads);
    if (const auto recommended = workgroup.getMaxParallelThreadCount(); recommended > 0)
        count = juce::jmin (count, static_cast<int> (recommended));
    return parallelEnabled ? juce::jmax (1, count) : 1;
}

void ParallelRackProcessor::prepareToPlay (double sampleRate, int blockSize)
{
    releaseResources();
    if (blockSize <= 0 || sampleRate <= 0.0) return;
    preparedBlockSize = blockSize;
    latencyInvalidated.store (false);
    auto longestLatency = 0;
    for (auto& lane : laneGraphs)
    {
        lane->buffer.setSize (lane->channels, blockSize);
        lane->buffer.clear();
        lane->midi.ensureSize (2048);
        lane->graph->setPlayConfigDetails (lane->channels, lane->channels, sampleRate, blockSize);
        lane->graph->prepareToPlay (sampleRate, blockSize);
        lane->graphLatency = juce::jmax (0, lane->graph->getLatencySamples());
        longestLatency = juce::jmax (longestLatency, lane->graphLatency);
        lane->watchLatency();
    }
    for (auto& lane : laneGraphs)
    {
        lane->alignmentDelay.setSize (lane->channels, longestLatency - lane->graphLatency);
        lane->alignmentDelay.clear();
        lane->delayPosition = 0;
    }
    setLatencySamples (longestLatency);
    audioWorkgroupContextChanged (workgroup);
    const auto limit = parallelThreadLimit();
    for (int i = 1; i < limit; ++i)
    {
        auto worker = std::make_unique<Worker> (*this, i);
        if (! worker->start (blockSize, sampleRate)) break;
        workers.push_back (std::move (worker));
    }
    processingThreads.store (static_cast<int> (workers.size()) + 1);
}

void ParallelRackProcessor::releaseResources()
{
    workers.clear();
    if (preparedBlockSize != 0)
        for (auto& lane : laneGraphs)
        {
            lane->stopWatchingLatency();
            lane->graph->releaseResources();
        }
    preparedBlockSize = 0;
    processingThreads.store (1);
}

void ParallelRackProcessor::audioWorkgroupContextChanged (const juce::AudioWorkgroup& group)
{
    workgroup = group;
    deviceWorkgroupActive.store (static_cast<bool> (group));
    // The previous cycle has joined. Workers read this only after dispatch.
    for (auto& lane : laneGraphs)
        for (const auto& node : lane->graph->getNodes())
            node->getProcessor()->audioWorkgroupContextChanged (group);
}

void ParallelRackProcessor::runAvailableLanes()
{
    for (;;)
    {
        const auto index = nextLane.fetch_add (1, std::memory_order_relaxed);
        if (index >= laneGraphs.size()) return;
        processLane (*laneGraphs[index]);
    }
}

void ParallelRackProcessor::processLane (Lane& lane)
{
    juce::AudioBuffer<float> block (lane.buffer.getArrayOfWritePointers(), lane.channels, cycleSamples);
    lane.midi.clear();
    lane.graph->setPlayHead (&blockPlayHead);
    lane.graph->processBlock (block, lane.midi);
    lane.graph->setPlayHead (nullptr);
    if (lane.graph->getLatencySamples() != lane.graphLatency)
        latencyInvalidated.store (true, std::memory_order_release);
    const auto delay = lane.alignmentDelay.getNumSamples();
    if (delay == 0) return;
    int end = lane.delayPosition;
    for (int channel = 0; channel < lane.channels; ++channel)
    {
        auto* data = block.getWritePointer (channel);
        auto* history = lane.alignmentDelay.getWritePointer (channel);
        end = lane.delayPosition;
        for (int i = 0; i < cycleSamples; ++i)
        {
            std::swap (data[i], history[end]);
            if (++end == delay) end = 0;
        }
    }
    lane.delayPosition = end;
}

void ParallelRackProcessor::processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    midi.clear();
    if (preparedBlockSize <= 0 || latencyInvalidated.load (std::memory_order_acquire))
    {
        audio.clear();
        return;
    }
    // No extra buffering cycle: all workers finish this same hardware block.
    // Oversized device callbacks are split using the existing prepared buffers.
    const auto position = getPlayHead() != nullptr ? getPlayHead()->getPosition() : juce::nullopt;
    auto activeWorkers = static_cast<int> (workers.size());
    if (const auto recommended = workgroup.getMaxParallelThreadCount(); recommended > 0)
        activeWorkers = juce::jmin (activeWorkers, juce::jmax (0, static_cast<int> (recommended) - 1));
    processingThreads.store (activeWorkers + 1, std::memory_order_relaxed);
    for (int offset = 0; offset < audio.getNumSamples(); offset += cycleSamples)
    {
        cycleSamples = juce::jmin (preparedBlockSize, audio.getNumSamples() - offset);
        blockPlayHead.position = position;
        if (blockPlayHead.position.hasValue())
        {
            if (auto samples = blockPlayHead.position->getTimeInSamples())
                blockPlayHead.position->setTimeInSamples (*samples + offset);
            if (auto seconds = blockPlayHead.position->getTimeInSeconds())
                blockPlayHead.position->setTimeInSeconds (*seconds + offset / getSampleRate());
        }
        // Copy every input before overwriting any output (including crossed routes).
        for (auto& lane : laneGraphs)
            for (int ch = 0; ch < lane->channels; ++ch)
            {
                if (juce::isPositiveAndBelow (lane->input + ch, audio.getNumChannels()))
                    lane->buffer.copyFrom (ch, 0, audio, lane->input + ch, offset, cycleSamples);
                else
                    lane->buffer.clear (ch, 0, cycleSamples);
            }
        nextLane.store (0, std::memory_order_relaxed);
        for (int i = 0; i < activeWorkers; ++i) workers[static_cast<size_t> (i)]->dispatch();
        runAvailableLanes(); // The hardware callback contributes a processing thread.
        for (int i = 0; i < activeWorkers; ++i) workers[static_cast<size_t> (i)]->joinCycle();
        for (int channel = 0; channel < audio.getNumChannels(); ++channel)
            audio.clear (channel, offset, cycleSamples);
        const auto muted = outputMute != nullptr && outputMute->load (std::memory_order_relaxed);
        if (! muted && ! latencyInvalidated.load (std::memory_order_acquire))
            for (auto& lane : laneGraphs)
                for (int ch = 0; ch < lane->channels; ++ch)
                    if (juce::isPositiveAndBelow (lane->output + ch, audio.getNumChannels()))
                        audio.copyFrom (lane->output + ch, offset, lane->buffer, ch, 0, cycleSamples);
    }
    // If mute/latency changes during an oversized callback, also gate chunks
    // that completed earlier in this same callback.
    if ((outputMute != nullptr && outputMute->load (std::memory_order_relaxed))
        || latencyInvalidated.load (std::memory_order_acquire)) audio.clear();
}
}
