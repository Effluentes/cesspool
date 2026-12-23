# 2026-12-23 — Review of the Telemetry Lab (uncommitted, on top of `f6f41f8`)

## Changes
- Split mixed responsibilities of the lab code (ADR-018, "Where the code lives"): package `monitoring/radio`, component `ultrasonic`, component `radio_authenticator`, library `composite_root::telemetry_app`, generic helpers to `foundation/core`.
- The actor watchdog is passed to `App::run()`; removed the static pointer in `App` and the shutdown path that nothing called.
- `StartupProbe` and the watchdog registration left `main.cc` and `QpHooks.cc`.
- `<linux/BenchSerial.hh>` is now `<posix/BenchSerial.hh>`: the kernel owns the `linux/` prefix.
- `RadioAuthenticator` has a source file, so it is compiled with the master firmware.
- No change of decisions, wire formats, NVS or default options.

## Verification
- `check_architecture.py` passes. CMake targets, paths and links were checked by a script. All C++ sources were checked with clangd, also with the watchdog, OTA and ultrasonic options on.
- Built with ESP-IDF 6.3-dev: master, simulator, `master_lab`, `slave`. Host tests: 175/175 passed.
- The builds found two errors that clangd could not see, both fixed: the linker skipped `QpHooks.cc` (now forced with `-u Q_onAssert`), and a test helper named `sample` collided with `std::sample`.
- Not run on hardware or in Wokwi. The signed OTA option was not built.

## Next step
- Commit, check the display and the knob in Wokwi, rebuild the dev container for ESP-IDF 6.1.1.
