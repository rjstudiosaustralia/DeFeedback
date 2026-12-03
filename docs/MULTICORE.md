# Multicore preview

Select **Settings → Plugin processing → Multicore** to process independent lanes concurrently. **Serial (one audio thread)** provides a comparison and fallback. The thread-limit selector caps the total audio threads, including the device callback; Automatic retains the existing core/workgroup limit. Changing either setting stops the engine and arms master mute; restart and unmute explicitly. Existing settings without the multicore preference remain serial. Fresh configurations default to multicore, with an automatic thread limit.

Version 0.11.1 avoids full lane redraws on each meter tick. The native display shows average AUDIO load, the PEAK callback duration against its block deadline, LATE callbacks exceeding that deadline, and DEVICE driver-reported XRuns. Peak and counts reset with RESET XRUNS. DEVICE shows N/A when unsupported, not a misleading zero. Driver and callback counts can describe the same incident. The legacy combined XRun value remains available in the remote API for compatibility.

**LATENCY** estimates the input-to-output trip through the device and rack. It includes the device's reported input and output latencies and the rack's longest compensated plugin delay. If the driver reports zero total I/O latency, the host uses two buffers for the I/O estimate. **PEAK** shows the longest measured player callback followed by its deadline. At 48 kHz, 32 samples allow 0.667 ms for the whole output block. A display of `0.444/0.667 ms` leaves 0.223 ms of headroom on the slowest measured block.

The new callback measurement includes the player buffer copies, plugin rendering and worker completion waits. It excludes device-manager work before and after the player call. It uses two monotonic clock reads and atomic counters per callback, with no logging or allocation on the audio thread. Timing counters persist across stop/start until reset; device/rate/buffer changes reset them.

The separate `DeFeedback Live Multicore.app` uses bundle ID `au.com.rjstudiosaustralia.defeedback-live.multicore`, its own single-instance identity, and its own settings at `~/Library/Application Support/RJ Studios Australia/DeFeedback Live Multicore/settings.xml`. Its defaults disable auto-start and launch at login. The optional remote defaults to port 8767 and remains disabled until selected. This preview does not import or overwrite the released app's settings.

## Scheduling and audio behavior

- Each lane owns a mono JUCE graph and its plugin instance. No instance is called concurrently with itself.
- Fixed real-time workers are created during preparation. The device callback also processes lanes, claiming work from the same atomic queue. No application-side worker creation or buffer allocation occurs during rendering.
- The automatic thread limit is the lowest of lane count, Apple Silicon performance-core count, and the device audio workgroup recommendation when present. A single lane uses the callback alone. Failed worker startup reduces the count, down to serial if necessary.
- macOS workers use preallocated Mach semaphores for dispatch and completion. Release/acquire atomics publish the input, workgroup and playhead snapshot before processing, then publish every output before the callback reads it. Workers retain their workgroup and leave it on their own thread during teardown or replacement.
- Every worker completes the current block before output is copied. There is no added block of buffering. The tradeoff is that one stalled plugin can still hold up the entire callback; this is not crash or hang isolation.
- Each mono graph aligns its dry and processed paths. The rack then aligns every lane to the longest lane latency, and master mute gates the final result after those delays. All inputs are copied before outputs are written, preserving crossed patches.
- A plugin latency notification latches silence immediately. The UI's regular status update arms master mute and schedules a rebuild while callbacks are detached. A manual unmute is required afterwards.
- Settings changes, worker teardown, graph construction, plugin serialization and editors stay off the audio workers. The host switches OFF and ON between whole device callbacks. It saves and destroys a detached AU on the message thread. An empty slot retains its reported latency for the aligned dry connection.

Apple's [audio workgroup guidance](https://developer.apple.com/documentation/audiotoolbox/understanding-audio-workgroups) describes why auxiliary real-time threads should join the device workgroup. A device exposing a workgroup does not by itself prove successful scheduling under live load.

## Staggered plugin warm-up

From 0.11.3, the optional **Multicore + staggered warm-up** setting prepares active plugins with different amounts of silent pre-roll before publishing them to the rack. No physical input is consumed and no warm-up output reaches the device. The amount cycles with lane order and stays below 10 ms per plugin. Live blocks keep the same channel mapping, deadlines, latency alignment and final mute. Ordinary Multicore or Serial keeps the original startup behavior for plugins whose initial internal state should be preserved without pre-roll.

On one WING at 48 kHz and 32 samples, ten De-Feedback 1.1.4 instances started together did their heavier work on the same block every six blocks. Staggered warm-up spread those calls across the six blocks without adding a pipeline delay. The cadence and benefit can differ with other plugins. [Measurements and methods](benchmarks/2026-12-02-m6-wing.json)

## Build and run separately

```sh
cmake -S . -B build-multicore -DCMAKE_BUILD_TYPE=Release \
  -DDEFEEDBACK_MULTICORE_PREVIEW=ON -DDEFEEDBACK_BUILD_PLUGIN_TESTS=ON
cmake --build build-multicore --parallel 4
ctest --test-dir build-multicore --output-on-failure
./scripts/package-adhoc.sh Release build-multicore "DeFeedback Live Multicore"
open "build-multicore/DeFeedbackLive_artefacts/Release/DeFeedback Live Multicore.app" --args --safe
```

The package script verifies arm64 and macOS 13 minimum compatibility and signs the completed bundle ad hoc. It does not notarize or publish the app.

## Validation on 2026-10-25

Test machine: Apple M1 Max, eight performance cores, 64 GiB RAM, macOS 26.6.2. Installed AUs: De-Feedback 1.1.4, Clear Voice Live 1.1.6, VoiceISO 1.0.6. No third-party plugin binaries or state are included in the repository.

Passed:

- Configuration round-trip and migration tests.
- Deterministic serial/parallel output comparisons at 32, 64, 128 and 512 samples, including short/oversized callbacks, crossed routes, unused output silence, varied plugin latency, master mute and zero-length blocks. Output was bit-identical and four lanes overlapped in execution.
- Worker creation/teardown, repeated serial/parallel and sample-rate changes, single-lane optimization, no concurrent invocation of an individual plugin, and changed-latency silence/reprepare checks.
- Real-AU mixed racks, parameter/state restoration, OFF/ON, bypass, dry-pass alignment and master mute. VoiceISO's noise-processing check also passed.
- Simulated native settings layout and authenticated remote processing-mode changes, including stop/mute and unchanged-selection behavior.

One existing integration failure remains: Clear Voice passes the test noise through unchanged (output/input energy ratio 1). The exact same check fails in the previously built 0.10.0 serial engine. Clear Voice instantiation, controls and dry routing work, but its active noise-processing performance could not be qualified in this environment. The cause has not been established; no licensing conclusion is inferred from this result.

## Performance method and limits

Run the optional benchmark with:

```sh
build-multicore/DeFeedbackPluginTests_artefacts/Release/DeFeedbackPluginTests --parallel-benchmark
```

It uses eight mono lanes at 48 kHz, through the production device-manager/player/rack path on a memory-only device. The callback and workers use real-time thread priority. For each buffer and rack, it measures serial, multicore, multicore, serial in that order, with 800 paced warm-up blocks and 1,200 measured blocks per run. It checks that master mute and latency invalidation are inactive. The two runs of each mode have equal sample counts.

These are callback elapsed times under synthetic input, not whole-process CPU consumption or actual interface XRuns. The memory device exposes no Core Audio workgroup, and measured blocks run back-to-back. Interface scheduling, workgroup behavior, thermal endurance and the live signal chain still require validation with the target device. Faster average callbacks do not guarantee that every block meets its deadline.

Clear Voice-only measurements and mixed racks containing it must be interpreted as including its observed pass-through state. Do not use them as an active Clear Voice capacity estimate. Multicore overhead may exceed the work saved in inexpensive or mostly bypassed racks; serial remains selectable.

## Recorded 0.11.0 results

[Raw measurements](benchmarks/2026-10-25-m1-max-multicore.csv). Means combine both runs; P99 is the worse of the two run P99 values. Deadline counts sum both runs (2,400 blocks per mode). Serial and multicore use the same new lane graphs, with workers disabled/enabled respectively. These ratios compare scheduling modes, not the complete 0.10.0 and 0.11.0 applications.

| Eight-lane rack | Buffer | Serial mean (ms) | Multicore mean (ms) | Speedup | Serial / multicore P99 (ms) | Over deadline, serial / multicore |
|---|---:|---:|---:|---:|---:|---:|
| De-Feedback | 32 | 0.409 | 0.175 | 2.34x | 1.956 / 0.814 | 400 / 400 |
| De-Feedback | 64 | 0.801 | 0.319 | 2.51x | 2.063 / 0.836 | 800 / 0 |
| De-Feedback | 128 | 1.605 | 0.611 | 2.63x | 2.338 / 0.910 | 0 / 0 |
| VoiceISO | 32 | 0.124 | 0.038 | 3.26x | 0.149 / 0.051 | 0 / 0 |
| VoiceISO | 64 | 0.237 | 0.051 | 4.64x | 0.263 / 0.065 | 0 / 0 |
| VoiceISO | 128 | 0.472 | 0.077 | 6.12x | 0.496 / 0.090 | 0 / 0 |

The 32-sample deadline is 0.667 ms; eight De-Feedback lanes still exceeded it on some blocks in multicore mode. The 64-sample deadline is 1.333 ms and the 128-sample deadline is 2.667 ms. No measured multicore blocks exceeded those deadlines for De-Feedback or VoiceISO in this run. This does not establish long-duration or hardware reliability.

## 0.11.1 general optimizations and live validation

The redraw optimization applies to every lane type: rows repaint on visual state changes, and meters repaint only when their visible pixel width or colour band changes. No device, machine model, plugin name or channel count is special-cased. Automatic processing still derives its limit from available cores, lanes and the device workgroup. A user-selected cap is optional and saved per installation; this experiment does not change automatic or buffer defaults.

Driver-independent regression tests cover 1, 3 and 12 lanes, caps of Automatic / 1 / 2 / 6, and 44.1 / 96 kHz. They verify cap bounds, exact routed samples and exactly one invocation per plugin. Existing serial/parallel equivalence tests also cover 32, 64, 128 and 512-sample blocks, latency alignment, oversized blocks, mute and teardown/reprepare.

[Live measurement data](benchmarks/2026-10-25-live-tuning.json) records one test setup on 2026-10-25: Waves SoundGrid at 48 kHz, eleven lanes with ten active De-Feedback instances and the final plugin switched off. Each short run warmed up for five seconds, reset its counters, then measured approximately thirty seconds with outputs muted but plugins still processing. State was polled once per second. No sampling profiler ran during these measurements.

| Audio threads | Buffer | Peak callback | Late callbacks | Mean callback load |
|---:|---:|---:|---:|---:|
| 8 | 64 | 1.298 ms | 0 | 30.24% |
| 6 | 64 | 1.316 ms | 0 | 29.35% |
| 4 | 64 | 1.422 ms | 10 | 32.58% |
| 2 | 64 | 1.805 ms | 7,368 | 44.66% |
| 4 | 128 | 1.496 ms | 0 | 34.03% |
| 6 | 128 | 1.322 ms | 0 | 29.74% |

A separate 120.76-second run with outputs unmuted, eight threads and 64 samples measured 90,736 callbacks, one deadline miss, a 1.922 ms peak and 29.83% mean callback load. The 64-sample deadline is 1.333 ms; the 128-sample deadline is 2.667 ms. SoundGrid's driver XRun counter was unavailable through this API throughout, so these observations cannot certify hardware underrun behavior. These short tests do not establish show readiness or cross-machine performance. There is no controlled before/after measurement of the redraw change, and no percentage speedup is claimed.

The local test setup was returned to Automatic processing and its original 64-sample buffer, routing and plugin states after testing. More headroom at 128 samples on this rig is an observation, not a new default.
