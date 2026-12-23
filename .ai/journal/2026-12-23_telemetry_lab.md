# 2026-12-23 — Deterministic telemetry lab

## Changes
- Added isolated ESP32 UART master/slave targets, optional ultrasonic sampling, Linux serial and file replay, policy comparison and bounded incident recording (ADR-018).
- Added named scenarios, virtual-clock component coverage, bounded state exploration, feature probes, SPSC comparison and capture reporting.
- Added the separately approved radio v1 schema and PSA adapter. No RF operation, NVS changes, new external dependencies, keys or eFuse writes.
- Added opt-in production actor watchdog probes, signed bench OTA and startup checks, release evidence tooling and CRA exercise notes.

## Verification
- IDE diagnostics and whitespace review only. No compiler, build, test, flash or hardware run requested or performed. Golden outputs are expectations, not observed results.

## Next step
- Follow `docs/lab/README.md` on the host first. Validate the UART bench, record measurements and confirm hardware and key lifecycle before any RF integration.
