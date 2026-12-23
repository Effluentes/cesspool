# 2026-12-23 — Wokwi Simulator Build without Bluetooth (uncommitted, on top of `f6f41f8`)

## Changes
- Diagnosed the `btController` watchdog report: the Bluetooth ROM waits for a baseband bit that the simulator never clears.
- Added `SimulatedProvisioningTransport`, `CONFIG_CESSPOOL_SIMULATOR`, `sdkconfig.simulator` and `platforms/esp32/simulator/build_firmware.sh` (ADR-013).
- `wokwi.toml` now points to `build/simulator`.
- The default home screen is now the main menu instead of the tank level, which has no live data yet. Stored configurations keep their value; sandbox tests were updated.
- Host tests are now CMake targets: one project in `tests/`, `check` target, `idf.py host_tests` from the firmware build. Removed `run_host_tests.sh` and `run_sandbox.sh` and the duplicated QP / Catch2 setup.
- Added 66 unit tests for `packages/` (configuration, provisioning, configuration sync, logs). Package tests that lived in the `SystemAO` and sandbox suites were moved there. `wifi` and `display` contain interfaces only and have no tests.
- Moved the first-configuration simulation from `sandbox/` to `cesspool/master/tests/sct/first_configuration/` as a component test. It now runs the production `App` and `SystemOrchestrator` instead of its own wiring, on a QP port without threads (ADR-014). Added `ut` / `mt` / `sct` levels.
- Moved the Wokwi build script to `platforms/esp32/simulator/`.
- `system_ao` and `provisioning_ao` no longer add a `packages/` include path by hand; `actors::common` already provides it.

## Verification
- Device and simulator firmware were built by the user; the simulator reached `OPERATIONAL` in Wokwi.
- The home screen change was made afterwards: not built, sandbox and host tests not run.
- The new test project was not configured or run yet; test sources were checked with clangd only.

## Next step
- Rebuild both firmware variants and run `idf.py host_tests`.
