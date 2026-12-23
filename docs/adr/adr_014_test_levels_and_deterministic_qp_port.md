# ADR-014: Host Test Levels and a Deterministic QP Port

- **Status:** Accepted
- **Date:** 2026-12-23
- **Context:** The first-configuration simulation wired the actors itself, so mistakes in `SystemOrchestrator` and `App` could not be found by any test. The production start-up path could not be used because the POSIX port of QP/C++ creates a thread per actor, which makes results depend on timing. The location and name of the simulation (`sandbox/`) did not show what it tests.
- **Decision:**
  1. Tests live next to the code they check and declare a level, which is also a CTest label:
     - `ut`: one library, `packages/*/*/tests/`
     - `mt`: single actors, `runtime/actors/*/tests/`
     - `sct`: the master firmware as one component, `cesspool/master/tests/sct/first_configuration/`
  2. `tests/` contains only the shared host project.
  3. Host tests use `tests/qp_port/DeterministicPort.cc`. As in the ESP-IDF port, `QActive::start()` runs the initial transition and `QF::run()` returns. It creates no threads; the test advances time and always dispatches the highest-priority ready actor.
  4. The host project builds the same `packages/` and `runtime/` CMake targets as the firmware.
- **Consequences:** Wiring, priorities, queue sizes and event pools in the component test are the production ones. Preemption and data races between tasks are not covered, and neither are `main.cc` and the ESP32 adapters; those need tests on the target. Tests of several components, for example master and slave, will be a separate `mct` level.
