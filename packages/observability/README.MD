# Telemetry & Observability

## Purpose

This module defines the shared abstractions, data formats and integration mechanisms for application observability. It should make system behaviour diagnosable without tying domain logic to a specific telemetry vendor.

The project covers the ESP32-C3 with ESP-IDF and QP/C++, devices communicating over CC1101, a Rust backend and a Flutter application. The architecture should account for both the constraints of the microcontroller and the capabilities of the server environment.

## Design principles

- **Modularity:** observability signals are separate but share stable types and context.
- **Low overhead:** instrumentation must not block critical paths or cause uncontrolled allocations.
- **Bounded resources:** buffers and queues have a defined capacity and an explicit overflow policy.
- **Vendor independence:** domain code uses abstractions, while integrations with libraries and backends stay in adapters.
- **Correlation:** logs, events and traces should be linkable to the same operation where it makes sense.
- **Controlled verbosity:** sampling, log levels and retention limit costs.
- **Self-diagnostics:** the system also measures the loss and latency of its own telemetry.
- **Privacy:** do not put personal data, secrets or large payloads in logs, metric labels or baggage unless necessary.

## Data taxonomy

The categories below form a broader diagnostic taxonomy. They are not all equivalent signals of a single standard. In OpenTelemetry terminology, the core signals are metrics, logs and traces; profiles are an evolving signal, baggage is used for context propagation, and events can be represented as logs.

| Category | What it describes | Examples |
|---|---|---|
| **Logs** | A record of a specific event with a timestamp and contextual fields | `radio.ack_timeout`, `config.accepted` |
| **Metrics** | Numeric aggregates describing behaviour and trends | number of retransmissions, response time, queue occupancy |
| **Traces** | The path of a single operation through components | BLE → `SystemAO` → `RadioAO` → slave → backend |
| **Profiles** | Samples showing how code uses resources | CPU time, call stacks, memory allocations |
| **Events** | Significant domain or system events | `SLAVE_CONNECTED`, `SYSTEM_DEGRADED` |
| **Context / correlation IDs** | Identifiers linking data to a single operation | `trace_id`, `span_id`, `operation_id` |
| **Baggage** | Small metadata propagated with the context | operation type, device identifier if safe and needed |
| **Exceptions / errors** | Information about errors and their classification | timeout, validation error, unhandled exception |
| **Crash reports / dumps** | Data collected on a crash or reset | reset reason, backtrace, memory dump if available |
| **Audit logs** | A trail of actions that require accountability | configuration change, permission update |
| **Diagnostic snapshots** | System state captured at a given moment | HSM state, memory, queue depth |
| **Flight recorder** | A bounded record of the last events before a failure | last state transitions and errors before a reset |
| **Resource telemetry** | Resource usage and resource pressure | heap, stacks, CPU, queues, task watchdog |
| **Network / protocol telemetry** | State and quality of communication | RSSI, ACK, retransmissions, lost frames |
| **Health / readiness** | Whether a component is running and ready for work | `RadioAO=ready`, backend unavailable |
| **Exemplars** | References from selected metric samples to traces | a latency sample pointing to a trace |
| **Sampling metadata** | Information about data selection rules | whether a trace was kept or dropped |

`Resource telemetry` and `Network / protocol telemetry` are primarily data categories, not required separate implementation modules. Similarly, a flight recorder can be a mechanism based on an event and log buffer rather than an independent signal format.

## Proposed directory structure

```text
telemetry/
├── README.md
├── api/                  # stable public interfaces
├── core/                 # shared types, clock, identifiers, resources
├── logs/                 # log API and formatting
├── metrics/              # counters, gauges, histograms
├── traces/               # spans and relationships between operations
├── profiles/             # profiling integration, when available
├── events/                # typed diagnostic/domain events
├── context/               # operation context and correlation IDs
├── sampling/              # sampling policies
├── buffering/             # bounded buffers and overflow policy
├── exporters/             # console, memory, storage, network
├── exceptions/            # error classification and reporting
├── crash_reports/         # integration with panic/crash diagnostics
├── audit/                 # audit of changes and operations
├── diagnostics/           # snapshots and flight recorder
├── health/                # component health/readiness and diagnostics
└── CMakeLists.txt         # if the directory is a CMake module
```

This structure is a proposal, not a requirement to create every module at once. Start with a minimal set and add directories when a concrete need arises.

## Role of each module

### `api/`

Public contracts used by the rest of the system, such as the logger, metrics recorder, tracer and context. Interfaces should be small and must not expose ESP-IDF, QP or Rust types, or a specific telemetry vendor.

### `core/`

Shared primitives: identifier types, a monotonic clock, component/device identification, a common record model and the schema version. Monotonic time is used to measure durations; wall-clock time can be used for correlation between devices if it is reliably synchronized.

### `logs/`

Structured records with a severity level, event name and fields. On the MCU, avoid expensive formatting in real-time paths. Consider recording event codes and arguments, and formatting them later.

### `metrics/`

- **Counter:** a monotonically increasing value, e.g. the number of timeouts.
- **Gauge:** an instantaneous value, e.g. free heap or queue depth.
- **Histogram:** a distribution of measurements, e.g. radio response time.

Use a limited number of labels. Do not use `trace_id`, packet numbers or an unbounded number of device identifiers as high-cardinality metric labels.

### `traces/`

Spans describing operations and their relationships. Traces are especially useful for operations that pass through many components. You do not need to create a full trace for every sensor reading; define a sampling policy.

### `profiles/`

Integration with CPU, call stack and allocation profiling. The capabilities will differ between the Rust server and the ESP32-C3. Profiling on the MCU should be optional and matched to the available tools and the CPU/memory budget.

### `events/`

Typed events that are meaningful to the system, e.g. an HSM state change, loss of connection to a slave or a switch to degraded mode. Events can be emitted to logs, traces or a local journal; they do not have to form a separate backend.

### `context/`

Explicit operation context with correlation identifiers. In an embedded system, avoid hidden global context if concurrent Active Objects could overwrite it. Pass the context in an event or message when it is needed.

### `baggage`

Metadata propagated along an operation. Use it sparingly: do not carry secrets, personal data or large structures. For radio communication, a small, versioned protocol header may be better than carrying the entire OpenTelemetry context.

### `sampling/`

Rules for selecting which traces and events to keep. On the device, choose simple, deterministic rules and limit the number of records; tail-based sampling is usually better done in the backend or a collector that sees the completed trace.

### `buffering/`

Bounded buffers/queues and an explicit overflow policy. Define which data may be dropped, aggregated or overwritten. Telemetry must not block the critical communication path.

### `exporters/`

Adapters that send data to the console, memory, persistent storage or the network. Domain logic should not depend on the transport or the telemetry backend.

### `exceptions/` and `crash_reports/`

Separate operational errors from process/device crashes. Do not assume that a full backtrace can always be saved after a panic; this depends on the configuration, the type of failure and the available memory.

### `audit/`

A journal of configuration changes and actions that require accountability. The audit trail should have defined retention and protection against unauthorized modification; it is not a replacement for ordinary logs.

### `diagnostics/`

Snapshots and the flight recorder. A snapshot shows the state at a given moment, while a flight recorder maintains a bounded buffer of recent events that can be preserved after a problem is detected or before a controlled restart.

### `health/`

Component state, e.g. `starting`, `ready`, `degraded`, `failed`, and the reason for not being ready. Health status should be based on actual operating conditions, not just on the fact that the task still exists.

## Implementation rules for ESP32-C3 and QP/C++

1. **No blocking:** `RadioAO` must not wait for a log to be exported over Wi-Fi. Where possible, the record goes into a bounded buffer.
2. **Explicit overflows:** counters of lost records, buffer overflows and export errors are part of the diagnostics.
3. **ISR-safe:** in interrupts, do not perform blocking I/O, allocate dynamically or format heavy messages.
4. **Separate priorities:** ordinary logs can be sampled or dropped; critical events should have a different policy that accounts for memory constraints.
5. **Measure time with the right clock:** monotonic time for latencies; wall-clock time for correlation, if synchronization is available.
6. **Do not mix metrics with identifiers:** metrics should have low cardinality; put the identifiers of specific operations in logs and traces.
7. **Version formats:** records that are stored persistently or sent between devices should have a schema version.
8. **Do not assume full OTel on the MCU:** the common data model can follow OpenTelemetry conventions, but the ESP32 implementation can be much lighter.
9. **Observe the telemetry:** monitor export latency, the number of dropped records, buffer usage and failures of the pipeline itself.
10. **Protect privacy:** filter secrets and sensitive data, especially in logs, baggage and crash reports.

## Example metrics for the radio system

| Name | Type | Meaning |
|---|---|---|
| `radio_tx_total` | Counter | Total number of transmissions |
| `radio_tx_retries_total` | Counter | Number of retransmissions |
| `radio_ack_timeout_total` | Counter | Number of ACK timeouts |
| `radio_ack_duration_ms` | Histogram | Distribution of ACK wait time |
| `radio_rssi_dbm` | Gauge | Last RSSI measurement |
| `runtime_queue_depth` | Gauge | Current queue depth |
| `runtime_queue_overflow_total` | Counter | Number of queue overflows |
| `telemetry_dropped_records_total` | Counter | Number of dropped telemetry records |
| `sensor_sample_age_ms` | Gauge | Age of the oldest/current sample according to the defined semantics |
| `system_state_changes_total` | Counter | Number of system state changes |

Choose names and units consistently; before exposing metrics to Prometheus or OpenTelemetry, also agree on a naming convention for the whole system.

## Proposed implementation order

1. `api/`, `core/`, `logs/` and `metrics/`.
2. `buffering/` and a simple `exporters/console`.
3. `context/` and `traces/` for operations that cross component boundaries.
4. `health/`, `diagnostics/` and `crash_reports/`.
5. `sampling/`, `audit/` and `profiles/` according to actual needs.
6. Backend integration with the OpenTelemetry Collector and visualization tools.

## Related concepts that are not separate signals

- **Context propagation:** carrying context between components.
- **Correlation IDs:** linking data to the same operation.
- **Sampling:** selecting which data to keep.
- **Exemplars:** linking a metric sample to a trace.
- **Telemetry pipeline:** collecting, processing and exporting data.
- **Semantic conventions:** standardized attribute names.
- **SLO / error budget:** reliability targets and the error budget; they use telemetry but are not signals.
- **Fault injection:** deliberately causing failures to verify resilience; this is a testing technique, not a type of data.

## Sources and standards

- [OpenTelemetry — Signals](https://opentelemetry.io/docs/concepts/signals/)
- [OpenTelemetry — Context propagation](https://opentelemetry.io/docs/concepts/context-propagation/)
- [OpenTelemetry — Baggage](https://opentelemetry.io/docs/concepts/signals/baggage/)
- [OpenTelemetry — Semantic conventions](https://opentelemetry.io/docs/concepts/semantic-conventions/)
- [ESP-IDF Programming Guide](https://docs.espressif.com/projects/esp-idf/en/stable/esp32c3/)
- [ESP-IDF — Heap memory debugging](https://docs.espressif.com/projects/esp-idf/en/stable/esp32c3/api-reference/system/heap_debug.html)
