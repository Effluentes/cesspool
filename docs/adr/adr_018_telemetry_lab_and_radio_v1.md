# ADR-018 — Deterministic telemetry lab and authenticated radio v1

Accepted 2026-12-23 for the lab. The radio contract is approved independently of RF transmission.

## Decision

Use `monitoring::level::decide` on both masters. A poll, an elapsed-time input and a sample
are the only inputs. `last`, `quality` and `alarm` are independent. Alarm thresholds and
timeouts belong to an immutable, versioned policy. Record the initial state before the oldest
retained step. Never send a borrowed buffer through QP. A dedicated `master_lab` target keeps
the unauthenticated, point-to-point UART fixture out of the production `master`.

The lab master requests a new measurement every second. A response is usable only for the
current poll and only once, strictly before 750 ms. Within one boot session its sequence must
increase. The sensor must acquire **after** receiving the request; the master's local poll time
is a conservative bound on sample age. At 3000 ms from that bound quality becomes stale.
Only an accepted measurement at or below 1500 mm clears an active alarm; only one at or above
1800 mm raises it. Policy 2 is observational and raises the clear threshold to 1600 mm.

## Radio contract (independent schemaVersion = 1)

`RadioV1.hh` defines payloads, not SPI commands or the CC1101 length, CRC or status bytes.
All integer fields use network byte order. Never transmit native object representations.

- Both directions start with bytes `43 4c 01`, then a one-byte type (`01` request, `02` reply),
  then 16 bytes of fresh unpredictable challenge from the master.
- A request has no body. A reply echoes the challenge and adds a nonzero 32-bit sensor boot
  session, nonzero 32-bit sequence and 16-bit level in millimetres (0–2000). Start a new boot
  session before reusing sequence numbers. No wall-clock synchronization is required.
- Append the first 16 bytes of HMAC-SHA-256 over all preceding payload bytes, including type
  and version. Use a separately provisioned random key per pair, with PSA policy restricted to
  this MAC and sign/verify usage. Both peers verify before acting. Total lengths: 36 and 46 bytes.
  Reject other versions, lengths and types. No fallback from radio to the UART parser.
- The master replaces its one pending challenge on each poll and consumes it on the first
  valid matching response. The domain still checks age and ordering. This is integrity and
  origin authentication, **not confidentiality**. It prevents old responses from being used
  on a new poll; it does not prevent repeated requests from consuming sensor energy.

No change to NVS v6, provisioning or cloud payloads. No keys are embedded. `RadioAuthenticator`
borrows an existing PSA key handle; key lifecycle, the radio driver, rate limits, region,
frequency, antenna, power and pin assignments must be settled before enabling RF. No RF build
is selected by this decision. Verify provider interoperability and allocation costs on target.

## Where the code lives

- `packages/monitoring/level` decides and records; `packages/monitoring/radio` holds the payloads
  and the `Authenticator` port; helpers without a domain are in `packages/foundation/core`.
- `TelemetryAO` is an actor only. `runtime/composite_root/telemetry_app` owns its queue and pools.
- Every device has its own component: `bench_uart`, `ultrasonic`, `radio_authenticator`.
- The actor watchdog is passed to `App::run()`. `main.cc` of the master only wires objects;
  `StartupProbe` and `ActorWatchdog` are in `cesspool/master/{include,src}`.
- `telemetry_ao` and `telemetry_app` are built only for the tests and `master_lab`.

## Consequences

The host uses virtual time and the same domain implementation. A recorder snapshot survives
ring wrap but not power loss; collect the serial stream from boot for off-device replay.
No periodic flash writes. A separate host process is required per live QP world. The opt-in
watchdog observes progress of the five production actors. The signed OTA installer is an
independent, physical bench exercise, never a radio command or an R&D security flag.
