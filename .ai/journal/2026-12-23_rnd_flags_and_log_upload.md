# 2026-12-23 — R&D Flags, Protocol v2 & Log Upload (uncommitted, on top of `f6f41f8`)

## Changes
- `rnd_flags.yaml` with `log_level` and `log_upload`, C++ generator, `configuration::rnd_flags` package (ADR-015).
- Server protocol v2 carries flags; `CloudSyncAO` applies them, counts down their lifetime and uploads logs (new state `uploading`).
- Shared log level (`LevelControl`), `CaptureSink`, `LogBatch`; the ESP32 console prints trace and debug records.
- Fixed the component test linking: QP callbacks are compiled into each executable instead of a static library.
- First run of the component test found two older firmware bugs, both fixed:
  - `ProvisioningAO` never restarted Bluetooth after a failure: `unavailable -> active` does not re-enter the superstate.
  - `DisplayAO` could assert (`qf_time:400`) and reboot when an input poll and the screensaver timeout fell on the same tick.

## Verification
- The user built the firmware and ran `idf.py host_tests`: 125 of 129 passed. The four failures come from the two bugs above; the fixes have not been built or run yet.
- The generator was run on the real file and rejected 11 deliberately invalid ones.
- C++ sources were checked with clangd only.

## Next step
- `idf.py build`, `idf.py host_tests`, then rebuild the simulator firmware.
