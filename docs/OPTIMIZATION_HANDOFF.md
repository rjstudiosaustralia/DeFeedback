# Optimization handoff to another computer

Prepared 2026-12-02. This is a durable summary of the development conversation and
verified repository state, not a copy of the entire chat or of either machine's
private runtime configuration. Recheck live state on the destination computer.

## Goal and user decisions

Continue improving DeFeedback Live's general efficiency and real-time reliability.
The user explicitly requires optimizations to apply across computers, drivers,
plugin mixes and channel counts. Their current running system is a place to test,
not the specification for application-wide defaults.

Earlier requests delivered per-lane plugin selection with adaptive controls and
Apply to all lanes, display/system sleep prevention, multicore processing, and
GitHub preview releases. Keep these behaviors while optimizing. The user prefers
concrete implementation and verified results, with a clear distinction between
automated tests and actual live-interface behavior.

## Later local M6 validation

The local `work/audio-host-reliability` branch builds preview 0.11.5. On the WING test rig, ten De-Feedback 1.1.4 lanes run at 48 kHz on USB 1–10, using 16×16 USB, 32 samples, Automatic threads and staggered warm-up. The 16-sample trial missed deadlines. A patched-pointer experiment measured less than 1 µs median savings on 16×16 and 48×48 with ten routes at 16 samples. Apple’s leak detector identified allocations associated with AU recreation. The host now reuses healthy AUs during ordinary starts. The current measurements, scope and reproducible tests are in [hardware validation](HARDWARE_VALIDATION.md). The 0.11.1 GitHub release below remains the earlier starting point.

## Verified source and releases

As checked on 2026-12-02:

- Active development branch: `codex/multicore-processing`.
- [PR #2](https://github.com/rjstudiosaustralia/DeFeedback/pull/2) is open and unmerged.
  A default clone of `main` does not contain this multicore work.
- Latest development commit before this documentation handoff:
  `636237884b95f15682b5cf2c93f3b30531068b6a`.
- [0.11.1 multicore prerelease](https://github.com/rjstudiosaustralia/DeFeedback/releases/tag/v0.11.1-preview.1)
  is tagged at that commit. Implementation commit: `a9d72db`; the release commit
  changes only the changelog. Earlier multicore implementation: `18621ce`.
- Packaged asset: `DeFeedback-Live-Multicore-0.11.1-adhoc-arm64.zip`.
  SHA-256: `b781f9b82a9c6253d277adef6b31fb23b5730ea3d9e7f12e7146dc579deff905`.
- Stable 0.10.0 and the separate multicore preview have distinct app/settings identities.
  Published preview binaries are Apple Silicon, macOS 13+, ad-hoc signed, not notarized.

## Get the complete source

For a new checkout:

```sh
git clone --recurse-submodules --branch codex/multicore-processing https://github.com/rjstudiosaustralia/DeFeedback.git
cd DeFeedback
```

For an existing checkout, first inspect `git status` and preserve local work. Then:

```sh
git fetch origin
git switch codex/multicore-processing
git pull --ff-only
git submodule update --init --recursive
```

Open this repository folder in Codex. `AGENTS.md` points here. Ask the new agent to
read the handoff and summarize the current baseline before modifying audio code.
Git transfers source and these notes; it does not transfer the installed application,
Audio Units, licenses, drivers, private app settings, or this conversation.

## Destination setup and private state

The user says the new computer is already running the app. Identify the actual
running executable, bundle version and settings location; do not assume it is the
multicore preview or that its setup matches the previous rig.

- Multicore settings: `~/Library/Application Support/RJ Studios Australia/DeFeedback Live Multicore/settings.xml`.
- Stable settings: `~/Library/Application Support/RJ Studios Australia/DeFeedback Live/settings.xml`.
- Keep the destination's current setup unless the user asks to migrate the old rack.
  Back it up privately before tests. Settings include serialized plugin state and
  remote credentials, and must never go into this public repository.
- If migrating a settings file, quit the relevant app before replacement, preserve
  the destination backup, and validate device names and routes on the new hardware.
- Vendor AUs and interface drivers must be installed/activated on the destination
  through their supported installers. They are not supplied by this repository.
- Build dependencies: Xcode command-line tools, CMake 3.25+, pinned JUCE submodule.
  Do not copy old CMake build directories to a new machine.
- Establish whether live audio is in use before disruptive work. Start test builds
  with `--safe`; run initial load checks muted. Muting still processes plugins.
  Keep track of the original engine/mute state and restore the intended state at end.

## Implementation map and invariants

- `Source/ParallelRackProcessor.cpp`: independent mono lane graphs, persistent
  real-time workers, callback participation in an atomic work queue, Mach semaphore
  dispatch/completion and Core Audio workgroup membership. Thread sizing is bounded
  by lanes, hardware performance cores, workgroup recommendation and optional user cap.
- Each plugin instance is invoked once per processing chunk and never concurrently
  with itself. All workers finish before the callback returns. There is no extra
  block of buffering; a hung in-process AU can still stall/crash the host.
- Dry/processed paths and lanes are latency-aligned. Inputs are copied before
  outputs to preserve crossed routes. Final master mute follows alignment. Latency
  changes latch silence and trigger a muted rebuild away from rendering.
- `Source/AudioEngine.*`: device lifecycle, lane/plugin setup, state capture and graph
  rebuilds. Setup changes detach/stop processing before modifying the graphs.
- `Source/MeasuredAudioPlayer.h`: player callback timing includes copies, plugin work
  and worker waits; excludes surrounding device-manager work. Two clock reads and
  atomic counters per callback. Peaks/counts reset with RESET XRUNS.
- `Source/MainComponent.cpp`: avoid unconditional full-row repaint; meters redraw
  when visible pixel width or colour band changes. No controlled before/after CPU
  speedup was established for this cleanup.
- `Source/AppConfig.*`, `SettingsPanel.h`, `RemoteControlPage.h`: persisted thread cap
  and native/remote controls. Zero means Automatic. Cap includes callback thread.
  Processing-setting changes stop/mute audio. Legacy combined XRuns remain in the API.
- `Source/SleepInhibitor.mm`: idle display/system sleep and App Nap prevention.
  Explicit Sleep or closing a laptop lid can still interrupt audio.
- `docs/PLUGIN_MODES.md`, `docs/REMOTE_CONTROL.md`, `docs/ARCHITECTURE.md`, and
  `docs/HARDWARE_VALIDATION.md` cover the rest of the host behavior.

## Build and validate

```sh
cmake -S . -B build-multicore -DCMAKE_BUILD_TYPE=Release \
  -DDEFEEDBACK_MULTICORE_PREVIEW=ON -DDEFEEDBACK_BUILD_PLUGIN_TESTS=ON
cmake --build build-multicore --parallel 4
ctest --test-dir build-multicore --output-on-failure
```

The build-job count above is for compilation, not the runtime audio thread count.
With the required vendor AUs installed, optional integration checks are:

```sh
build-multicore/DeFeedbackPluginTests_artefacts/Release/DeFeedbackPluginTests --mixed
build-multicore/DeFeedbackPluginTests_artefacts/Release/DeFeedbackPluginTests --pass-through
build-multicore/DeFeedbackPluginTests_artefacts/Release/DeFeedbackPluginTests --voiceiso
build-multicore/DeFeedbackPluginTests_artefacts/Release/DeFeedbackPluginTests --parallel-benchmark
```

The benchmark uses a memory-only device, not the destination interface. Do not run
heavy builds/offline benchmarks concurrently with a quiet live measurement. See
`docs/MULTICORE.md` for limitations. `Tests/RemoteModeTests.py` targets the isolated
simulated QA app on port 8766; do not repoint it at a live rack.

```sh
./scripts/package-adhoc.sh Release build-multicore "DeFeedback Live Multicore"
open "build-multicore/DeFeedbackLive_artefacts/Release/DeFeedback Live Multicore.app" --args --safe
```

Do not launch two copies of the same app identity to compare them. Use controlled
sequential runs and retain a known working binary/settings backup.

## Historical evidence and remaining questions

The 2026-10-25 rig was an M1 Max, SoundGrid at 48 kHz, eleven lanes with ten active
De-Feedback instances and the final plugin OFF. This is historical, not the current
state of either computer. Raw measurements and full method are in `docs/MULTICORE.md`
and `docs/benchmarks/2026-10-25-live-tuning.json`.

- Short 64-sample runs: eight/six audio threads had no measured callback misses;
  four had ten; two had 7,368. Short 128-sample runs had more timing headroom.
- The longer unmuted eight-thread/64-sample run measured 90,736 callbacks over
  120.76 seconds, one deadline miss, 1.922 ms peak and 29.83% mean callback load.
  The deadline was 1.333 ms. This was not a dropout-free qualification.
- The driver's own XRun counter was unsupported. N/A must not be interpreted as
  zero errors. Callback misses, combined JUCE XRuns and driver errors are not
  interchangeable and may overlap.
- Sampling the running process perturbed timing during diagnosis. Profiles locate
  work; quiet unprofiled measurements establish comparative performance.
- Tests passed for configuration, deterministic serial/parallel equivalence,
  routing, mute, latency, worker lifecycle, mixed-plugin state and VoiceISO DSP.
  Cap coverage includes 1/3/12 lanes, Automatic/1/2/6 threads, 44.1/96 kHz; block
  coverage includes 32/64/128/512 and oversized callbacks.
- Clear Voice's noise-reduction check passed noise unchanged in both the old serial
  build and preview. Instantiation/control success does not establish active DSP.
  Cause remains unknown; do not attribute it to licensing without evidence.
- No universal thread-count recommendation, redraw percentage speedup, hardware
  underrun guarantee or long-duration qualification has been established.

First measure the destination's unchanged baseline, recording app/source version,
hardware/OS, interface/driver, plugin versions and modes, active lanes, sample rate,
buffer, actual worker count, mute/UI state and background load. Then compare one
general code change at a time on identical workloads. Favor callback-tail latency
and correctness over average CPU alone. Use multiple rack sizes/mixes and buffer
sizes to check generality; keep machine-specific tuning as local preferences.

Save sanitized new evidence in `docs/benchmarks/` and update the validation notes.
Ship future changes in a new commit/version/tag; do not overwrite published assets.
