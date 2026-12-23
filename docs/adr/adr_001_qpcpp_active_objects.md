# ADR-001: QP/C++ Active Objects + HSM as Concurrency Model

- **Status:** Accepted
- **Date:** 2026-12-22 (established in commit `524ab16`)
- **Context:** ESP32 firmware concurrently handles OLED display, NVS storage, Wi-Fi, provisioning, and radio sensors. Traditional shared-state mutex designs risk races and deadlocks.
- **Decision:** Use QP/C++ Active Objects (`vChavezB/qpcpp` @ `435131fdb5ffe5cb383aa16b5cf596a1b462167a`) with the `esp-idf` port on hardware, `posix` port on host, and a `1 ms` periodic `esp_timer` (`"qp_tick"`).
- **Consequences:**
  - Share-nothing concurrency via typed events; zero mutexes in domain logic.
  - No blocking calls allowed inside run-to-completion (RTC) steps.
  - Deterministic host-side testing with virtual clock ticks.
