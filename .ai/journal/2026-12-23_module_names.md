# 2026-12-23 — Module Names (uncommitted, on top of `61a38c8`)

## Changes
- Removed 62 leftover files: 60 that had been deleted before and came back with `61a38c8`, the build log `a.txt` and the unused `observability/logs/interface/Logger.hh`.
- Renamed modules, namespaces, CMake targets and include paths (ADR-019). New modules: `device/identity`, `monitoring/bench`.
- `check_architecture.py` also checks the namespaces in `packages/`.

## Verification
- ESP-IDF 6.3-dev builds: master, master with actor watchdog, simulator, `master_lab`, `slave`. `master_linux` builds on its own.
- Host tests: 176/176 passed.
- Not run on hardware or in Wokwi.

## Next step
- Commit including the deletions (`git add -A`), then check the display and the knob in Wokwi.
