# Cesspool telemetry lab

Start with a recorded incident, then change only the source of measurements. This is a
development bench, not an installation in a tank. The sensor firmware and `master_lab` do
not replace the production `master`. No CC1101 transmission or key provisioning is enabled.

## Reproduce the incident without a board

The standalone Linux executable needs a C++26-capable CMake/compiler pair and `std::expected`.
It has no ESP-IDF, QP or Catch2 dependency.

```sh
cmake -S cesspool/master_linux -B build/linux
cmake --build build/linux --target master_linux
lab=cesspool/master/tests/sct/telemetry
build/linux/master_linux --features
build/linux/master_linux --replay "$lab/incident.inputs"
build/linux/master_linux --verify "$lab/incident.trace"
python tools/bench_pair.py build/linux/master_linux > pair.trace
build/linux/master_linux --verify pair.trace
```

The fixture is a **specified result**, not a hardware capture. At event 2, 1850 mm raises
the alarm. Polls go unanswered. At event 5 the value is stale but the alarm stays active.
Event 6 is a delayed zero for an older poll. At event 7 the restarted sensor reports
1550 mm. Policy 1 holds the alarm, policy 2 clears it. Only policy 1 produces the output.
The first difference goes to stderr; stdout contains only replayable records. Event 10
clears both alarms with a fresh 500 mm reply.

`bench_pair.py` is the two-process variant. It starts the serial master on a Linux
pseudo-terminal, skips two responses and delivers a delayed low measurement followed
by a new session and a duplicate. It checks ten decisions in order. Unlike virtual
time, this exercises the OS serial path and depends on real scheduling; a host stall
can exceed the 750 ms response deadline. Replay its own trace, not the fixture timestamps.

Inputs are decimal, one per line: `P now_ms` requests a sample, `T now_ms` only advances
time, `S now_ms poll_ms boot sequence level_mm` delivers one response. Verification accepts
the canonical decision stream from boot, including version, consecutive index, input, reason,
quality, alarm and last level (`-` for unknown). It stops at the first mismatch. A valid
prefix does not prove that the end of the capture is present. Retain start/end timestamps
and an independent record count. Do not concatenate sessions across master resets.

## Switch masters

1. Follow [wiring and sensor selection](wiring.md) for two ESP32s. Use a terminal that
   captures the master console from boot without adding prefixes. Keep `Bench` info logs.
   With a high reading, disconnect the sensor TX line for several poll periods, then
   reconnect it. Repeat after restarting the sensor. Collect a separate 24-hour run.
2. Extract and verify one capture. Use a new output path:

   ```sh
   python tools/bench_report.py console.log bench.trace --master build/linux/master_linux
   ```

   The report measures host-independent times from actor submission to decision, not
   sensor-to-display latency. Counts without an accepted reply include rejected, missing
   and in-flight responses. Check UART errors, counters and output drops separately.
   Stale-to-fresh duration is not the physical reboot duration. Capture the reset edge
   separately for that measurement. A gap invalidates replay; do not renumber events.
3. Disconnect the ESP32 master. Connect a **3.3 V** USB–UART adapter to the slave UART2
   as in the wiring guide. On Linux or a Raspberry Pi with the same compiler capabilities:

   ```sh
   build/linux/master_linux --serial /dev/ttyUSB0 > linux.trace
   ```

   This master uses the same poll format and domain. To compare exact decisions use
   `--verify` on one device's trace, not two live runs with different clocks.

## Test and measure

`LevelTests` covers named scenarios, a bounded four-round state exploration, recorder
wrap, type constraints and representation. `RadioTests` covers the radio payloads and the
authenticator boundary, `FoundationTests` the capacity of the SPSC queue.
`TelemetryTests` drives one QP world with a virtual clock and replays the resulting steps
100 times. The Linux CTest cases cover the golden trace and invalid verification input.

```sh
cmake -S tests -B build/host-tests
cmake --build build/host-tests --target LevelTests RadioTests TelemetryTests telemetry_queues
build/host-tests/bin/LevelTests '[telemetry]'
build/host-tests/bin/RadioTests '[radio]'
build/host-tests/bin/TelemetryTests '[telemetry]'
build/host-tests/bin/telemetry_queues
```

The optional queue comparison runs single-threaded bursts on the deterministic host port.
It measures enqueue-to-dequeue latency, drops and storage, not multicore performance.
The QP pool is shared and its event block is larger than a raw reading. Do not infer that
the faster host path should replace the actor bus. Check native atomic support on the MCU.

Before promoting any result, attach the board revision, compiler and SDK versions, code
revision, policy, input trace, run duration, stack minima, minimum free pool blocks and
queue slots, RAM/flash deltas and an allocation trace after warmup. Separate application
allocations from IDF/TLS. Record missed polls and, if measured, joules per accepted sample.
Report missing data explicitly. No physical results are included in the fixtures.

## Independent exercises

- [Radio contract and constraints](../adr/adr_018_telemetry_lab_and_radio_v1.md): binary
  v1 is not the text fixture. Host tests substitute a recording provider, not real HMAC.
- [Actor watchdog](watchdog.md) and [signed OTA with rollback](ota.md) target the regular
  master in separate, explicitly configured builds. Do not use the telemetry image as
  an OTA candidate. Neither the simulator nor a passing host replay proves device recovery.
- [Release evidence and CRA exercise](release.md) describes host CI and release artifacts.
- For a three-minute demonstration: show a stale high alarm, replay the actual capture,
  inspect the first policy difference, then show rollback on the separate signed master.
  For each result document the hypothesis, baseline, evidence, limits and adoption decision.
