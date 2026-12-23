# ADR-002: Deferred Startup Configuration Load via 1-Tick `QTimeEvt`

- **Status:** Accepted
- **Date:** 2026-12-22 (commit `7edd7f8`)
- **Context:** `SystemAO::readingConfig::Q_ENTRY_SIG` executes synchronously inside `QActive::start()` before the FreeRTOS task exists. Self-`POST` during `start()` is fragile on the ESP-IDF port.
- **Decision:** Arm `configLoadTimer_` for `toQpTicks(1ms)` on `readingConfig::Q_ENTRY_SIG` and disarm on `Q_EXIT_SIG`.
- **Consequences:**
  - Safe startup on ESP-IDF.
  - Host tests must advance the virtual clock by 1 tick (`fixture.advanceStartupLoad()`) before draining `SystemAO`'s queue.
