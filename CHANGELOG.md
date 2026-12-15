# Changelog

## 0.12.0 — Stereo edition

- Set DeFeedback Live Stereo as the default build with independently selectable mono and stereo lanes in native and remote patching.
- Route stereo lanes through a native two-channel Audio Unit with separate left and right metering, bypass, and rack latency compensation.
- Keep Stereo’s app identity and settings folder so it can run alongside earlier editions.

## 0.11.6 — Local multicore preview (2026-12-03)

- Slimmed the native rack strips and setup area. Editing a lane name keeps audio running and retains every plugin instance.
- Preserved the last open device settings when starting without the interface. A stopped rack with a pending latency change stays muted until it is rebuilt and manually unmuted.
- Batched committed control changes into one settings save after a burst. Shutdown flushes the latest values. Meter updates reuse lane references and cached remote device metadata.
- Companion 0.4.1 keeps one poll active per connection and discards responses from previous hosts.

## 0.11.5 — Local WING validation build (2026-12-02)

- Restored per-worker completion events after the single-event experiment missed deadlines at 16 samples on the WING.
- Retained the AU lifecycle fix. Each restart assigns silent warm-up phases to the currently active lanes, including racks edited since their last start.

## 0.11.4 — Local multicore preview (2026-12-02)

- The audio callback joins all dispatched workers with a single completion event. If the callback finishes last, it can deliver the block immediately.
- Ordinary engine starts and duplicate device notifications reuse healthy Audio Units when the device format and processing setup match. The host still releases an AU when its lane goes OFF or into host bypass.

## 0.11.3 — Local staggered warm-up preview (2026-12-02)

- Added **Multicore + staggered warm-up** to native and browser Settings. Active plugins can process different amounts of silence during setup, spreading recurring work across hardware blocks. This adds no buffering to live audio.
- Warm-up is opt-in. Existing racks keep their previous startup behavior. Each active AU receives less than 10 ms of silent pre-roll per preparation. OFF and host BYPASS lanes have no AU to warm up.

## 0.11.2 — Local multicore preview (2026-12-02)

- Automatic thread sizing includes additional Performance cores on Macs with multiple performance tiers. Rack size, the device workgroup and the user's thread limit still bound the number of workers and the callback thread together.
- OFF and host BYPASS release the lane's Audio Unit instance. The host saves parameter and opaque state for reactivation. Switching OFF keeps the current dry-path delay and the other lanes running. Previously used plugins can leave vendor code mapped by Core Audio or a registered factory.
- Callback and late-block counters use 64-bit storage for continuous operation.
- Added installed-AU checks for cold OFF/BYPASS lanes, on-demand restore and concurrent rendering during repeated OFF/ON transitions.

## 0.11.1 — Multicore tuning preview 1 (2026-10-25)

- Repaint lane backgrounds only when their state changes, and repaint meters only when the displayed level or colour changes.
- Add a saved maximum audio-thread count in native and browser Settings, still bounded by available lanes, cores and the device workgroup.
- Measure the full player callback and show peak duration, block deadline, late callbacks and separate driver XRuns. Unsupported driver counters display N/A.
- Reset timing measurements alongside XRuns and expose the diagnostics through the authenticated remote API.

## 0.11.0 — Multicore preview 1 (2026-10-25)

- Added independent lane graphs processed by persistent real-time workers, with the Core Audio callback also processing lanes. Workers join the device audio workgroup when available.
- Added automatic worker sizing, serial mode in native/browser Settings, and a processing-thread count. Existing saved setups remain serial until changed.
- Preserved latency alignment across lanes without adding a block of latency, with master mute after alignment and a muted rebuild when a plugin changes latency.
- Added a separate Multicore preview bundle with independent settings and auto-start disabled by default.
- Added deterministic parallel/serial audio comparisons, lifecycle checks and an offline benchmark using installed plugins.

## 0.10.0 — 2026-09-20

- Added per-lane De-Feedback, Clear Voice Live and VoiceISO selection in Settings, with adaptive rack controls and Apply to all lanes.
- Preserved names/routes while switching plugins; saved independent plugin state and editor layouts per lane with migration from legacy racks.
- Updated browser and Companion controls for mixed racks, per-lane plugin identity and stale-command rejection.
- Applied sample-rate restrictions across the full rack and included graph latency in the estimate.
- Prevented display sleep as well as idle system sleep and App Nap for the lifetime of the app.
- Added mixed-plugin configuration, real-AU, remote and Companion checks.

## 0.9.0 — 2026-09-15

- Added VoiceISO mode using its exact installed AU identity, Strength 0–120%, native Full/Lite editor access, bypass status, and independent saved rack.
- Migrated settings to three isolated state banks while retaining format 6 De-Feedback/Clear Voice sessions.
- Changed plugin OFF in every mode to suspend DSP and pass dry audio. BYPASS also passes dry; master mute and engine stop still silence outputs.
- Kept OFF/ON transitions on the same plugin instance, with dry/processed latency alignment and live output metering.
- Added browser and Companion VoiceISO mode controls plus a dedicated Companion Strength action on the 0–120% scale.
- Added real-AU tests for three-mode restoration and dry pass across OFF, BYPASS, native bypass, latency compensation and master mute.

## 0.8.0 — 2026-09-15

- Added Settings with De-Feedback / Clear Voice Live 1.1 mode selection and staged native input/output patching.
- Moved patch controls out of native and browser lane strips to make room for processing controls.
- Kept separate saved racks, plugin state, parameter snapshots and editor layouts per mode, with safe legacy migration.
- Added Clear Voice Strength/Dereverb (0–10), LOW/HIGH CPU, ZERO/LOW latency, supported-rate checks and graph-delay reporting.
- Made mode and patch changes stop the engine and mute outputs; CPU/latency changes require a stopped engine.
- Added browser/Companion mode and Clear Voice controls with mode-aware stale-lane-command rejection.
- Added opt-in memory-only integration tests against the installed AUs.

## 0.7.0 — 2026-09-06

- Added custom LAN access codes between 4 and 64 characters and retained one-click random code generation.
- Added an explicit no-code mode for isolated control networks, with prominent warnings in the Mac and browser interfaces.
- Added persistent HttpOnly, SameSite browser authentication cookies so approved browsers survive browser and app restarts for up to one year.
- Made browser logout and every access-code/protection change revoke remembered-browser authentication.
- Added a packaged Bitfocus Companion module using the current Node 22 module runtime.
- Added Companion actions for absolute and stepped Strength/Sensitivity, lane bypass, plugin Mute, lane plugin on/off, master output mute, engine state, XRun reset, and Core Audio device refresh.
- Added Companion live feedbacks, variables, and ready-made master/lane presets, including rotary Strength control.
- Added CI validation and packaging for the Companion module.

## 0.6.0 — 2026-09-06

- Added a per-lane `PLUGIN` on/off control in both the native rack and LAN browser remote.
- Made an inactive lane suspend its De-Feedback processor and hard-gate its output to silence without discarding its route, parameters, plugin state, or editor layout.
- Added neutral inactive lane styling and explicit `INACTIVE - OUTPUT SILENT` status reporting.
- Added an idle-system-sleep assertion and App Nap prevention for the lifetime of the application, with status visible locally and remotely.
- Added a compact 900-pixel-wide native layout and taller resize range for portrait displays while retaining full-size controls and vertical lane scrolling.
- Persisted per-lane plugin activity with safe migration of older configurations to enabled.

## 0.5.2 — 2026-09-03

- Corrected the deployment configuration so release binaries genuinely target macOS 13 instead of inheriting the build Mac's newer OS version.
- Moved the Apple Silicon architecture and macOS deployment settings before compiler initialization for reproducible clean builds.
- Added local packaging and GitHub CI checks that reject any binary not stamped for macOS 13 and arm64.
- Clarified the distinction between binary compatibility and hardware qualification for older macOS, De-Feedback, and audio-driver combinations.
- Kept the audio engine and signal-processing paths unchanged.

## 0.5.1 — 2026-09-01

- Fixed browser Mute and Bypass controls remaining visually stale after a click kept keyboard focus inside a lane.
- Added immediate red/yellow lane feedback while commands are being accepted, followed by authoritative state reconciliation from the Mac.
- Published plugin Mute and routing changes immediately instead of waiting for the next periodic status update.
- Added pressed-state accessibility metadata to browser Mute and Bypass buttons.
- Isolated the UI QA app's instance identity and LAN port so it can run beside an installed DeFeedback Live instance without affecting live audio.

## 0.5.0 — 2026-09-01

- Added an optional responsive full-control LAN browser interface, disabled by default.
- Added authenticated control of Core Audio device refresh/selection, sample rate, buffer, engine, master output mute, auto-start, launch-at-login, lanes, routing, Strength, plugin Mute, bypass, and XRun reset.
- Added live browser meters, CPU, latency, XRun, plugin, lane-state, and safety status reporting.
- Persisted an eight-digit access code for monitor-free launch-at-login operation.
- Added code rotation, memory-only browser sessions, failed-login rate limiting, no-store/security response headers, and a self-contained page with no cloud assets.
- Kept every network operation off the Core Audio callback by publishing state snapshots and queuing commands to the message thread.
- Disabled input/output channels already assigned to another browser lane and retained server-side exclusive-route validation.
- Added mobile and tablet layouts with live-use colors matching the Mac interface.
- Avoided graph rebuilds for remote lane-name-only changes and avoided full state-file writes during a remote Strength drag.
- Restricted the settings file containing the remote code to the current macOS user.
- Added headless setup, HTTP/VLAN safety, recovery, architecture, and hardware-validation guidance.

## 0.4.0 — 2026-09-01

- Removed the fixed ten-lane application ceiling.
- Made lane capacity follow the selected Core Audio device's available input/output pairs.
- Enabled every input and output channel reported by the selected Core Audio driver after device open.
- Added clear feedback when every device channel pair is assigned.
- Restored every saved lane instead of truncating settings at ten.
- Added the current lane count and device-pair capacity to the signal-flow summary.
- Rebuilt lane choices when Core Audio devices are refreshed.
- Made package filenames follow the built app version automatically.
- Prepared the repository for public release under GNU AGPLv3.
- Added explicit independence, warranty, and live-audio risk notices.
- Added an in-app `ABOUT / SAFETY` notice for testers.
- Embedded the licence, disclaimer, and corresponding-source location in release packages.
- Updated GitHub Actions to Node 24-based releases with read-only repository permissions.
- Promoted the public build to GitHub's Latest release and added direct download/install guidance.

## 0.3.0 — 2026-08-30

- Renamed the engine control to `START ENGINE` / `STOP ENGINE`.
- Renamed and clarified the independent master output safety mute.
- Added green processing, yellow bypass, red mute/error, and neutral stopped lane treatments.
- Added explicit per-lane state text for engine stop, plugin mute, master mute, and bypass.
- Rebuilt the lane headings and controls on one shared layout geometry.
- Widened the Strength fader and increased the minimum live window width.
- Added an isolated no-audio UI preview build for safe visual QA beside a running Release instance.

## 0.2.0 — 2026-08-30

- Restore the main window and each open De-Feedback editor to its saved layout.
- Added an explicit Core Audio device refresh control.
- Added separate raw-input and post-output meters to every lane.
- Renamed operator dry pass to `BYPASS` in the lane flow.
- Added a resettable session XRun counter.
- Added inline De-Feedback Strength and plugin Mute controls.
- Prevented duplicate input and output assignments in both the UI and engine.

## 0.1.0 — 2026-08-30

- Added an arm64-only native macOS Audio Unit host.
- Added targeted De-Feedback 1.1.4 discovery and stale Core Audio cache recovery.
- Added up to ten mono processing lanes with arbitrary input/output mapping.
- Added separate hosted plugin editor windows.
- Added device, sample-rate, and buffer controls.
- Added atomic post-plugin global mute for silent load testing.
- Added explicit dry-pass warnings and invalid-route detection.
- Added CPU, latency, peak, and XRun telemetry.
- Added atomic setup/plugin-state persistence, auto-start, and launch-at-login.
- Added safe debug launch, tests, CI, and hardware qualification documentation.
