# Project context for coding agents

Before optimizing or moving this app to another computer, read
`docs/OPTIMIZATION_HANDOFF.md`, `docs/MULTICORE.md`, and `README.md`.

- Optimize the general host implementation across machines, audio devices, plugins,
  sample rates and rack sizes. The current computer is a test rig; do not hard-code
  its driver, channel count or best-performing thread count as universal defaults.
- Inspect the target computer's installed/running app, source revision and current
  audio setup before changing it. Preserve its routes, plugin states and preferences;
  back up settings privately before installation or disruptive tests.
- Preserve sample-exact routing, dry/processed and cross-lane latency alignment,
  final master mute, OFF/dry behavior and no concurrent calls to one plugin instance.
- Keep allocations, worker creation, plugin serialization, disk/network operations
  and UI work outside audio rendering. Preserve callback/worker synchronization.
- Distinguish average load, worst callback duration, late callbacks, driver XRuns and
  audible behavior. Unsupported driver counters are unknown, not zero. Benchmark
  without an attached sampling profiler, and report the tested configuration.
- Use the separate multicore preview for this development work. Follow the build
  and validation commands in the handoff; run checks appropriate to the change.
- Never commit settings XML, remote access codes/tokens, plugin binaries, licenses,
  activation data or signing credentials. Keep sanitized measurements in `docs/`.

User instructions take precedence over this guidance. Historical test permission
does not establish whether a newly encountered audio system is currently in use.
