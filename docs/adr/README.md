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
| [ADR-009](./adr_009_first_configuration_provisioning.md) | First Configuration over Bluetooth LE with Two-Phase Credential Commit | Accepted | 2026-12-23 |
| [ADR-010](./adr_010_cloud_configuration_sync.md) | Server Configuration Sync over HTTPS with Decorated Payload Formats | Accepted | 2026-12-23 |
| [ADR-011](./adr_011_flash_layout_4mb.md) | 4 MB Flash Layout with Two OTA Slots and Versioned `sdkconfig.defaults` | Accepted | 2026-12-23 |
| [ADR-012](./adr_012_zero_trust_identity_and_user_server.md) | Zero-Trust Device Identity and User-Selected Server | Accepted | 2026-12-23 |
| [ADR-013](./adr_013_simulator_provisioning_transport.md) | Separate Simulator Firmware with a Simulated Provisioning Transport | Accepted | 2026-12-23 |
| [ADR-014](./adr_014_test_levels_and_deterministic_qp_port.md) | Host Test Levels and a Deterministic QP Port | Accepted | 2026-12-23 |
| [ADR-015](./adr_015_rnd_flags_and_log_upload.md) | Remote R&D Flags, Server Protocol v2 and Log Upload | Accepted | 2026-12-23 |
| [ADR-016](./adr_016_layer_rules_and_input_port.md) | Checked Layer Rules, Presentation Package and Separate Input Port | Accepted | 2026-12-23 |
| [ADR-017](./adr_017_foundation_and_responsibilities.md) | Foundation Package, One Preferences Type and Naming Rules | Accepted | 2026-12-23 |
| [ADR-018](./adr_018_telemetry_lab_and_radio_v1.md) | Deterministic Telemetry Lab and Authenticated Radio v1 | Accepted | 2026-12-23 |
| [ADR-019](./adr_019_module_names.md) | Module Names Describe Their Content | Accepted | 2026-12-23 |
| [ADR-020](./adr_020_pins_in_yaml.md) | Board Pins Are Defined in `rnd_flags.yaml` | Accepted | 2026-12-23 |
| [ADR-021](./adr_021_esp32c3_master.md) | The Master Runs on an ESP32-C3 | Accepted | 2026-12-23 |
