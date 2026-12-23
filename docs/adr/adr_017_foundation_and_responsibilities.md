# ADR-017: Foundation Package, One Preferences Type and Naming Rules

- **Status:** Accepted
- **Date:** 2026-12-23
- **Context:** The layers were correct (ADR-016), but some responsibilities were still mixed. The server protocol included the NVS codec only for its checksum. Language, screensaver and home screen were declared in three types and copied field by field. `CloudSyncAO` also decided which logs to send. `main.cc` contained the QP/C++ callbacks. Enumerators used four naming styles.
- **Decision:**
  1. `packages/foundation/core` holds building blocks without a domain: `FixedString` and `crc32()`. It depends on nothing. Code that belongs to a domain must not move there.
  2. `configuration::UserPreferences` is the only type for what the user can change. `Configuration`, `PreferencesEvt` and the server response contain it. The NVS record and the wire format keep their layout.
  3. `observability::logs::LogUploadQueue` decides what is sent and when; `CloudSyncAO` only sends.
  4. `cesspool/master/src/main.cc` only wires objects. The QP/C++ tick and assertion handler are in `QpHooks.cc`.
  5. Types in `platforms/esp32/observability` have no `Esp32` prefix, because the namespace already says it.
  6. Enumerators are `camelCase`, checked by `.clang-tidy`. QP/C++ signals keep `UPPER_CASE_SIG`. Names in `rnd_flags.yaml` stay `lower_snake_case`; the generator converts them.
  7. Signals, error codes and directories that nothing used were removed. Add them again together with the code that needs them.
- **Consequences:** Numeric values of persisted and transmitted enums are unchanged, so stored configurations and servers stay compatible. A server address with an invalid port is now rejected; a stored configuration with such an address, which could never work, counts as invalid and starts the first configuration.
