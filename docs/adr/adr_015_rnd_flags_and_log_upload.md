# ADR-015: Remote R&D Flags, Server Protocol v2 and Log Upload

- **Status:** Accepted
- **Date:** 2026-12-23
- **Context:** Some behavior must be changed on a running device, first of all the log level, later experimental features. Kconfig needs new firmware. Logs were visible only on the serial console, every logger kept its own copy of the level, and ESP-IDF removes debug messages at compile time.
- **Decision:**
  1. `rnd_flags.yaml` is the only definition: types, wire numbers, defaults and lifetimes. `tools/generate_rnd_flags.py` turns it into C++ while CMake configures; an invalid file stops the build. The server must use the same file. Kconfig remains the place for build variants.
  2. Overrides live in RAM only. The server sends the complete list with every response, so a missing flag means its default value. The device enforces `expires_after` itself, and repeating an override never extends it.
  3. Unknown flags and values are ignored, so devices and servers can be updated in any order. Flags of an unclaimed device are ignored.
  4. `log_level` sets a `LevelControl` shared by all loggers through `LogEmitter`.
  5. While `log_upload` is on, log entries are kept in a RAM buffer of 32 records and sent in batches of up to 2 KB, at most every 5 s, between two configuration polls. After a failure the batch is kept and tried again after the next successful poll.
- **Rule:** nothing that weakens pairing, TLS or authentication may become a flag.

## Wire format v2 (`application/vnd.cesspool.config.v2`)

- The frame version is 2; v1 is no longer accepted. No server had been deployed.
- The response of ADR-010 is extended after `claimCode` with `flagCount(1)` and, per flag, `id(1) value(1) remainingSeconds(2)`. At most 16 flags. `remainingSeconds` 0 leaves the limit to the device.

## Contract for log servers

- `POST <base>/api/v1/device/logs` with the same `Authorization` header and `Content-Type: text/plain`, UTF-8, one entry per line:
  - `<microseconds since boot> <severity> <scope> <message>`
  - `dropped <count>` when the buffer overflowed
- Answer with any 2xx status and `Content-Length: 0`. A batch may arrive twice if the answer is lost.

- **Consequences:** About 7 KB more static RAM (buffer, batch and a larger HTTPS request). Overrides end with a restart, but the server sends them again while they are active there, so it should count down `remainingSeconds` itself. Only 2 KB per 5 s fit, so a very busy trace log loses entries, which the `dropped` line reports. Logs must never contain secrets; this now matters more because they leave the device.
