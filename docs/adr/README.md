# Architectural Decision Records (ADR)

Each significant architectural decision has its own file following `adr_NNN_short_name.md`.

| ID | Title | Status | Date |
|---|---|---|---|
| [ADR-001](./adr_001_qpcpp_active_objects.md) | QP/C++ Active Objects + HSM as Concurrency Model | Accepted | 2026-12-22 |
| [ADR-002](./adr_002_deferred_startup_config_load.md) | Deferred Startup Configuration Load via 1-Tick `QTimeEvt` | Accepted | 2026-12-22 |
| [ADR-003](./adr_003_single_config_writer_system_ao.md) | `SystemAO` as Single Writer for Configuration | Accepted | 2026-12-22 |
| [ADR-004](./adr_004_strict_gcc_warnings.md) | Strict GCC Warning Policy (`-Werror`) | Accepted | 2026-12-22 |
| [ADR-005](./adr_005_target_senior_architecture.md) | Target Architecture Direction (Staff / Principal Blueprint) | Accepted | 2026-12-22 |
| [ADR-006](./adr_006_atomic_nvs_blob_and_fixed_string.md) | Zero-Heap `FixedString`, `constexpr` CRC32 Codec & Atomic NVS v5 Blob | Accepted | 2026-12-23 |
| [ADR-007](./adr_007_type_safe_event_bus_and_cpp23_guards.md) | Type-Safe Event Bus, `std::chrono` Ticks & Compile-Time Priority Guards | Accepted | 2026-12-23 |
| [ADR-008](./adr_008_otel_observability_and_cpp26.md) | OpenTelemetry-Aligned Zero-Heap Observability, C++26 & Repo Tooling | Accepted | 2026-12-23 |
