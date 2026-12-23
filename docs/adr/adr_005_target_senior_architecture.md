# ADR-005: Target Architecture Direction (Staff / Principal Blueprint)

- **Status:** Accepted
- **Date:** 2026-12-22
- **Context:** Baseline audit at commit `7edd7f8` identified heap usage in `Configuration`/`Display`, non-atomic multi-key NVS writes, 10 ms encoder polling, missing watchdog/crash diagnostics, and `screensaver` hierarchy bugs.
- **Decision (details in `docs/architecture/06_target_architecture_senior.md`):**
  1. Zero-heap `FixedString` + atomic CRC32 NVS blob (completed in ADR-006).
  2. Split `DisplayAO::operational` into sibling `interactive` and `screensaver` states (completed).
  3. Event-driven input via ESP32 PCNT / ISR instead of 10 ms polling (Stage 3).
  4. Two static QP event pools (`smallPoolSto_` + `mediumPoolSto_`) (completed).
  5. `RTC_NOINIT_ATTR` crash breadcrumbs (completed) + ESP-IDF TWDT + `observability` logger (Stage 3).
  6. Catch2 v3 host tests (completed) + unified `CMakePresets.json`.
- **Consequences:** Executed incrementally across 4 stages without disrupting hardware bring-up.
