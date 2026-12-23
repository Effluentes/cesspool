# Cesspool

**ESP32 firmware for a cesspool monitoring system, built on Active Objects, hierarchical state machines and a hexagonal architecture.**

![C++26](https://img.shields.io/badge/C%2B%2B-26-00599C?logo=cplusplus&logoColor=white)
![ESP-IDF 6.x](https://img.shields.io/badge/ESP--IDF-6.x-E7352C?logo=espressif&logoColor=white)
![Platform: ESP32](https://img.shields.io/badge/platform-ESP32-333333)
[![License: 0BSD](https://img.shields.io/badge/license-0BSD-green)](./LICENSE)

The goal is a master node that collects tank-level readings from remote sensor nodes over a CC1101 radio link and presents them on a local display. The master node's runtime, user interface and configuration storage are in place. Sensing, radio and network connectivity are still to come; see [Project status](#project-status).

## Contents

- [Project status](#project-status)
- [Highlights](#highlights)
- [Architecture](#architecture)
- [Hardware](#hardware)
- [Getting started](#getting-started)
- [Testing](#testing)
- [Repository layout](#repository-layout)
- [Documentation](#documentation)
- [Contributing](#contributing)
- [License](#license)

## Project status

The project is under active development and is not ready for production use.

| Area | Status | Notes |
|---|---|---|
| System lifecycle and fault recovery | Implemented | Bounded retries, controlled reboot, factory reset |
| Display and menu | Implemented | English and Polish UI, configurable home screen and screensaver |
| Persistent configuration | Implemented | Single CRC32-protected NVS record |
| Structured logging | Implemented | OpenTelemetry-aligned records, ESP-IDF console output |
| Device provisioning (BLE / SoftAP) | Stub | A device without stored configuration stays on the first-configuration screen |
| Wi-Fi | Skeleton | State machine exists; no ESP32 adapter, not wired in |
| Sensors, CC1101 radio and slave node | Planned | No live tank measurements yet |
| OTA update | Planned | Menu entry only |
| Remote R&D flags and log upload | Implemented | Defined in [`rnd_flags.yaml`](./rnd_flags.yaml); needs a server, not tested on hardware |
| Task watchdog and heartbeats | Planned | |

Details and priorities are in the [technical backlog](./docs/backlog/improvements.md).

## Highlights

- **No shared mutable state between actors.** Each subsystem is a QP/C++ Active Object with its own event queue and run-to-completion processing.
- **Static event memory.** Events come from two fixed-size pools, and configuration uses fixed-capacity strings. Runtime and domain hot paths do not allocate from the heap.
- **Compile-time safety.** Signals are bound to their event types, timeouts use `std::chrono`, and duplicate actor priorities are rejected by the compiler.
- **Portable domain code.** `packages/` contains no QP/C++, FreeRTOS or ESP-IDF headers.
- **Robust persistence.** Configuration is versioned, validated and checked with CRC32 before use.
- **Crash diagnostics.** QP assertion details are kept in RTC memory and reported on the next boot.
- **Strict builds.** Project code is compiled as C++26 with an extensive GCC warning set and `-Werror`.

## Architecture

Dependencies point towards the platform-agnostic packages. Concrete hardware types are known only to the composition root.

```mermaid
flowchart TD
    master["cesspool/master<br/>Composition root"]
    runtime["runtime<br/>Active Objects and orchestration"]
    packages["packages<br/>Domain models and ports"]
    esp32["platforms/esp32<br/>Hardware adapters"]
    qp["QP/C++"]
    idf["ESP-IDF / FreeRTOS"]

    master --> runtime
    master --> esp32
    runtime --> packages
    runtime --> qp
    esp32 -. implements .-> packages
    esp32 --> idf
    qp --> idf
```

### Active Objects

| Priority | Actor | Responsibility | State |
|---:|---|---|---|
| 4 | `SystemAO` | Lifecycle, fault recovery, sole owner of stored configuration | Active |
| 3 | `ProvisioningAO` | First-time device setup | Started, stub |
| 2 | `WiFiAO` | Network connectivity | Not wired in |
| 1 | `DisplayAO` | Screens, menu navigation and user input | Active |

A higher number means a higher priority. The QP time base is 1 ms.

### System lifecycle

```mermaid
stateDiagram-v2
    [*] --> initializing
    initializing --> operational : configuration loaded
    initializing --> firstConfiguration : configuration missing or invalid
    firstConfiguration --> operational : provisioning completed
    initializing --> faulted : storage error
    operational --> faulted : critical fault
    faulted --> initializing : retry after 2 s, up to 3 times
    faulted --> rebooting : unrecoverable or retries exhausted
    operational --> rebooting : reset requested
    rebooting --> [*] : hardware restart
```

This is a simplified view. The complete transition tables are in the [`SystemAO`](./docs/architecture/02_system_ao.md) and [`DisplayAO`](./docs/architecture/03_display_ao.md) documentation.

## Hardware

The master runs on a NodeMCU ESP-C3-32S-Kit (ESP32-C3, 4 MB flash). It can also be built for an ESP32 DevKitC V4.

Display, knob and buttons are one module (1.3 inch OLED with EC11 encoder, 65 × 35 mm). Power it with 3.3 V.

| Module | ESP-C3-32S-Kit | Function |
|---|---|---|
| `SDA`, `SCL` | GPIO8, GPIO2 | SH1106 display, I²C address `0x3C` |
| `TRA`, `TRB` | GPIO6, GPIO7 | Knob |
| `PSH` | GPIO10 | Press the knob: confirm |
| `CON` | GPIO0 | `CONFIRM` button, same function |
| `BAK` | GPIO1 | `BACK` button; in the main menu it opens the home screen |

For a display with an SSD1306 controller, switch off `CESSPOOL_DISPLAY_SH1106` in `idf.py menuconfig`. The simulator does this itself, because Wokwi has only the SSD1306.

The pins of both boards are defined in the section `pins` of [`rnd_flags.yaml`](./rnd_flags.yaml) and compiled into the firmware. After a change, move the wires in `diagram.json` as well.

The same circuit is described in [`diagram.json`](./diagram.json) for the [Wokwi](https://wokwi.com/) simulator.

## Getting started

### Prerequisites

- ESP-IDF 6.1.1 with the ESP32-C3 toolchain, or Docker with a Dev Containers-compatible editor
- Network access for the first build, which downloads QP/C++

The [dev container](./.devcontainer/devcontainer.json) is the quickest way to start: open the repository in your editor and choose **Dev Containers: Reopen in Container**. It is based on the official `espressif/idf` image and includes the ESP32 toolchain, host compiler, clangd, clang-format and clang-tidy.

The base image is pinned to ESP-IDF 6.1.1. To move to a newer 6.x release, change `DOCKER_TAG` in `devcontainer.json` and rebuild the container.

### Build

From the repository root, in a shell with the ESP-IDF environment loaded:

```bash
idf.py build
```

The chip comes from `sdkconfig.defaults`. If `sdkconfig` was created for another chip, run `idf.py set-target esp32c3` once; it replaces `sdkconfig` and clears the build directory.

### Flash and monitor

Replace the port with the one used by your board:

```bash
idf.py -p /dev/ttyUSB0 flash monitor
```

Press `Ctrl+]` to leave the monitor.

### Simulate

Wokwi does not emulate Bluetooth, so it needs its own firmware variant:

```bash
bash platforms/esp32/simulator/build_firmware.sh
```

Then start the simulator from the Wokwi extension in your editor; [`wokwi.toml`](./wokwi.toml) already points to this build. A simulated phone completes the first configuration with the `Wokwi-GUEST` network. This firmware skips pairing, so never flash it to a real device.

## Testing

Host tests run the production code on a PC in virtual time, without ESP32 hardware. They require CMake 3.25 or newer and GCC 14 or newer. The first run downloads Catch2.

```bash
idf.py host_tests
```

The tests are a separate CMake project, because they are compiled for the PC. Without ESP-IDF, use it directly; Python 3 with PyYAML is required:

```bash
cmake -S tests -B build/host-tests
cmake --build build/host-tests --parallel --target check
```

The Catch2 suite covers the actors (startup, first configuration, fault recovery, reset flows, display) and the platform-agnostic code in `packages/` (configuration storage, provisioning and server protocols, logging). Tests live next to the code they check and have three levels:

| Level | Scope | Location | Target |
|---|---|---|---|
| UT | One library | `packages/*/*/tests/` | `check_ut` |
| MT | Single actors | `runtime/actors/*/tests/` | `check_mt` |
| SCT | The whole master firmware on virtual hardware | `cesspool/master/tests/sct/` | `check_sct` |

After the first run, a single level can be started with, for example, `cmake --build build/host-tests --target check_sct`.

To run a subset after building, pass a test name or tag:

```bash
./build/host-tests/bin/SystemAOHostTests --list-tests
./build/host-tests/bin/SystemAOHostTests "[screensaver]"
```

## Repository layout

```text
.
├── cesspool/             Entry points: master (product), master_lab, slave and master_linux (lab)
├── runtime/
│   ├── actors/           Active Objects, signals, events and typed event bus
│   └── application/      Application startup and actor orchestration
├── packages/             Platform-agnostic domain models and port interfaces
├── platforms/esp32/      ESP-IDF implementations of the ports, Wokwi firmware build
├── tests/                Host test project
├── cmake/                Build helpers and compiler flags
├── docs/                 Architecture, decision records and backlog
├── rnd_flags.yaml        R&D flags and the pins of the boards
├── diagram.json          Wokwi circuit
└── wokwi.toml            Wokwi firmware configuration
```

## Documentation

| Topic | Document |
|---|---|
| Documentation index | [docs/README.md](./docs/README.md) |
| Overview and boot sequence | [01_overview_and_boot.md](./docs/architecture/01_overview_and_boot.md) |
| System state machine | [02_system_ao.md](./docs/architecture/02_system_ao.md) |
| Display state machine | [03_display_ao.md](./docs/architecture/03_display_ao.md) |
| Provisioning, Wi-Fi and event bus | [04_provisioning_and_wifi.md](./docs/architecture/04_provisioning_and_wifi.md) |
| Configuration storage | [05_configuration_nvs.md](./docs/architecture/05_configuration_nvs.md) |
| Target architecture | [06_target_architecture_senior.md](./docs/architecture/06_target_architecture_senior.md) |
| Architectural decisions | [ADR index](./docs/adr/README.md) |

## Contributing

Before submitting a change:

1. Read the project rules in [`AGENTS.md`](./AGENTS.md), especially the architectural boundaries and memory constraints.
2. Format C++ code with the repository's `.clang-format` configuration.
3. Make sure both `idf.py build` and the host tests pass.
4. Record significant architectural decisions in [`docs/adr/`](./docs/adr/README.md).

Code, comments, documentation and commit messages are written in English. Please also read the [Code of Conduct](./CODE_OF_CONDUCT) and the [security policy](./SECURITY).

## License

Released under the [BSD Zero Clause License](./LICENSE). Third-party dependencies, including QP/C++ and u8g2, are covered by their own licenses.
