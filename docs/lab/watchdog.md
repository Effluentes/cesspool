# Master actor watchdog — ESP32 lab check

The firmware option `-DCESSPOOL_ACTOR_WATCHDOG=ON` is off by default. Set it in the
firmware CMake cache (for example, `idf.py -DCESSPOOL_ACTOR_WATCHDOG=ON reconfigure`).
Use `OFF` to undo it; omitting the option does not clear a cached value.

The opt-in build requires `CONFIG_ESP_TASK_WDT_EN=y` and `CONFIG_ESP_TASK_WDT_INIT=y`.
Use a 5 s timeout initially. IDF owns the timeout, idle-task subscriptions and panic
policy. Without `CONFIG_ESP_TASK_WDT_PANIC=y`, a timeout normally **reports** the
stall rather than rebooting the board. For recovery testing, also select a rebooting
panic policy. Disconnect OpenOCD: a debugger can disable the watchdog.

## What is measured

At QP startup the master registers five separate TWDT users: `SystemAO`, `WiFiAO`,
`CloudSyncAO`, `DisplayAO` and `ProvisioningAO`. This happens after the actors start
and before the first tick. A failed display initialization starts no actors and no
users; a failed input initialization still leaves all five supervised.

Each actor wakes on its own 250 ms one-shot `QTimeEvt`. Only dispatch of that exact
event resets its user and rearms its timer. An idle actor therefore stays healthy.
A stalled actor can have only one pending probe; the tick source and other actors
cannot reset its user. Each queue gets one extra slot and external callbacks keep
that margin free. IDF allocates user records at startup; probes use static storage
and no event pool or steady-state heap. The users stay registered until the next reset.

This detects a stalled event loop, not a missing network response, stale data, or
incorrect logic that keeps dispatching. A stalled tick can implicate all five.
Startup before registration and any additional lab actors are outside this check.

## Bench procedure

1. Use a disposable board and capture serial output. With no network or input, wait
   at least three timeout periods. Repeat after provisioning, in the screensaver,
   and while Wi-Fi reconnects. Expect no actor timeout.
2. In a temporary lab-only build, suspend **only** `DisplayAO`'s task after startup
   while it waits for an event, leaving the scheduler, idle tasks and QP tick running.
   Do not halt the CPU or hold a lock. Keep the board idle to avoid other queue traffic.
3. Expect the TWDT report to name `DisplayAO` as a user that did not reset in time.
   Allow two timeout periods because IDF feeds the shared timer in rounds. Check
   serial output for a reboot only when the panic and reboot policies request one.
4. Remove the suspension, repeat the idle check and repeat with another actor.
   With the CMake option off there should be no named actor subscriptions; ordinary
   IDF watchdog checks remain independent. Never ship the fault injection.
