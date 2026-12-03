# LAN remote control

DeFeedback Live provides an optional full-control browser and Bitfocus Companion interface for operating a monitor-free Apple Silicon Mac on a trusted local network.

## Enable and connect

1. Connect the Mac and control device to the same trusted private network.
2. In DeFeedback Live, enable `Enable full-control LAN remote`.
3. Use `ACCESS` to enter your own 4–64-character code, generate a random one, or explicitly disable code protection.
4. Use `COPY DETAILS` or note the displayed `http://IP-address:8765` address and access information.
5. Open the address in a current browser and enter the code. A successful browser is remembered for one year.
6. Enable `Launch at login` if the app should return after the macOS user logs in.
7. Enable `Auto-start audio` only after the restored routes and output state have been qualified on the target system.

The remote-enabled state, access mode, and code are saved. Applying any change in `ACCESS` immediately restarts the listener and invalidates every remembered browser. `LOG OUT` forgets the current browser. Simply disabling and re-enabling the remote closes/reopens the socket without making trusted browsers authenticate again.

No-code mode is intended only for an isolated control network. It gives every device that can reach the Mac's remote port full control and is displayed as a red warning in both interfaces.

## Available controls

The browser can:

- refresh and select the Core Audio device;
- select a supported sample rate and buffer size;
- start or stop the complete audio engine;
- mute or unmute all physical outputs;
- view latency, callback CPU, meters, and XRuns;
- reset the session XRun counter;
- add, remove, and rename lanes;
- change exclusive mono input/output routes;
- load or unload each lane’s selected Audio Unit without losing its route or settings;
- adjust De-Feedback Strength and plugin Mute;
- enable or disable dry bypass; and
- change auto-start and launch-at-login preferences.

The browser confirms engine start and master-output unmute in its normal UI. These dialogs reduce accidental clicks but are not an authorization boundary; an authenticated client has full control. The native Audio Unit editor cannot be rendered remotely, but all De-Feedback parameters currently exposed by this host are available in the lane strip.

## Network and credential safety

The preview server uses HTTP without transport encryption. The code and session traffic can be observed by another party with access to the same untrusted network. Therefore:

- use a dedicated wired control network or isolated VLAN where practical;
- do not port-forward or otherwise publish TCP `8765` to the internet;
- do not use the remote on public, venue-guest, or shared Wi-Fi;
- use a DHCP reservation or static control-network address for a headless Mac;
- regenerate the code after giving temporary access to another operator;
- disable the remote when it is not needed; and
- always retain an independent console or hardware mute.

The custom code and a separate random browser token are stored in the app's settings file, which is restricted to the current macOS user. Login failures are delayed, and the browser receives its token in an HttpOnly, SameSite=Strict cookie that lasts up to one year. The cookie cannot be read by page JavaScript. It is not marked `Secure` because this preview is served over ordinary LAN HTTP; network isolation remains essential. The page loads no third-party scripts, fonts, analytics, or cloud resources.

## Bitfocus Companion

Download the Companion `.tgz` from the matching GitHub release and import it in Companion 3.4 or newer. Add the DeFeedback Live connection using the Mac's address, port, and access code. Leave the code blank only when code protection is disabled. The module keeps its authentication cookie in memory, re-authenticates automatically, and exposes button/dial actions plus live feedbacks and variables. See [Bitfocus Companion control](COMPANION.md).

## Headless limitations and recovery

DeFeedback Live remains a macOS GUI login item rather than a system service. A macOS user must log in after reboot, and FileVault may require physical or approved remote login before that session exists. Closing the app quits both audio and remote control.

Before relying on monitor-free operation:

1. verify launch-at-login after a full reboot;
2. verify the Mac's control IP address remains stable;
3. verify `SCREEN & SYSTEM AWAKE` is shown, then qualify display-sleep, lid, explicit-sleep, and OS-update behavior for the installation;
4. confirm remote access still works when the preferred interface is disconnected at launch;
5. confirm device refresh and recovery after powering the interface later;
6. test a complete browser disconnect/reconnect without interrupting audio; and
7. retain Screen Sharing or physical keyboard/display access for recovery.

While the app is running it holds a macOS assertion against idle system sleep and also disables App Nap. It does not override an explicit Sleep command or guarantee operation with a laptop lid closed. Verify the assertion on the target machine with `pmset -g assertions` during qualification.

If the listener cannot bind to `8765`, the native app reports the error and leaves the remote off. Another local service may already be using that port.

## Audio-thread boundary

The network thread never calls the real-time audio callback or plug-in graph directly. The 10 Hz app timer publishes read-only state snapshots for browser polling. Authenticated commands are queued onto the JUCE message thread, where the same validated device, routing, and plug-in-control operations used by the native interface are performed. A stalled or malicious browser connection can delay network responses, but it cannot block the Core Audio callback.

## Per-lane plugins (0.10)

Browser Settings contains a plugin selector for each lane beside its input/output patches, plus an explicit Apply to all lanes shortcut. Changes stop the engine and mute outputs. Each strip uses its own plugin's controls and scale; Clear Voice CPU/latency changes require a stopped engine.

State includes per-lane `pluginMode` and `pluginName`. Top-level `pluginMode` is `mixed` when plugins differ, otherwise the common plugin ID. Per-lane Clear Voice and delay fields remain available. Strength and Dereverb API values are normalized 0–1.

- `setLanePluginMode`: `id`, `value: "defeedback" | "clearvoice" | "voiceiso"`, and current lane `pluginMode` for stale-command checking.
- `setPluginMode`: `value` applies one plugin to every existing lane, retaining names and patches, and sets the default for new lanes.
- `setLaneClearVoiceControl`: `id`, `control: "dereverb" | "cpu" | "latency"`, normalized `value`, and `commit`.

Include the target lane's current `pluginMode` with lane commands. The host rejects a mismatched plugin identity for that lane. Global master mute remains available regardless of this guard. `updateLane` still supports patches and validates exclusive routing. OFF and BYPASS pass dry audio; master mute overrides both.

The multicore preview accepts optional `staggerWarmup` on `setParallelProcessing` and reports the saved preference as `staggerPluginWarmup` in state. Omitting the field preserves the current preference. The warm-up applies in multicore mode.

### Optional crash recovery on a dedicated Mac

Enable **Launch at login** in the installed app. With the Xcode command-line tools installed, run `scripts/macos/install-crash-recovery.sh` to watch the installed multicore preview in the current user's login session. Pass a different installed app path as the first argument to watch the stable build. The agent attaches to an already running instance and reopens it ten seconds after an abnormal exit. A normal Quit leaves the app closed. Force Quit can trigger recovery. The app uses its saved **Auto-start audio** preference when reopened.

To remove recovery, run `launchctl bootout "gui/$(id -u)/au.com.rjstudiosaustralia.defeedback-live.crash-recovery"` and remove `~/Library/LaunchAgents/au.com.rjstudiosaustralia.defeedback-live.crash-recovery.plist`. Registration and crash-reopen messages go to `~/Library/Logs/DeFeedback-Recovery.log`.
