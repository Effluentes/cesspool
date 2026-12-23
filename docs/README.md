# `cesspool` Project Documentation

> Human-readable entry point. All documentation is organized into small, focused files.
> Synced: `2026-12-23` (post Stage 1 + Stage 2 + Modern C++23 refactor).

## Architecture & Step-by-Step Flows (`docs/architecture/`)
1. [01. Architecture Overview, Hardware & Boot Sequence](./architecture/01_overview_and_boot.md)
2. [02. `SystemAO` State Machine](./architecture/02_system_ao.md)
3. [03. `DisplayAO` State Machine & HMI](./architecture/03_display_ao.md)
4. [04. First Configuration, `WiFiAO`, `CloudSyncAO` & Type-Safe Event Bus](./architecture/04_provisioning_and_wifi.md)
5. [05. Configuration Persistence (ESP32 NVS v6 & Codec)](./architecture/05_configuration_nvs.md)
6. [06. Target Architecture (Staff / Principal Embedded Blueprint)](./architecture/06_target_architecture_senior.md)

## Embedded Lab (`docs/lab/`)
- [Start with a replay, connect two ESP32s, switch to a Linux master and collect release evidence](./lab/README.md)

## Technical Backlog (`docs/backlog/`)
- [Prioritized Improvements (P0–P3)](./backlog/improvements.md)

## Architectural Decision Records (`docs/adr/`)
- [ADR Index (`docs/adr/README.md`)](./adr/README.md)

## File-Backed Memory & Engineering Journal (`.ai/`)
- [Project Memory (`.ai/MEMORY.md`)](../.ai/MEMORY.md)
- [Engineering Journal (`.ai/journal/README.md`)](../.ai/journal/README.md)
