# ADR-003: `SystemAO` as Single Writer for Configuration

- **Status:** Accepted
- **Date:** 2026-12-22 (commit `7edd7f8`)
- **Context:** Multiple actors (`DisplayAO`, `ProvisioningAO`, future `WiFiAO`) need configuration state. Allowing multiple writers to touch NVS directly risks races and state divergence.
- **Decision:** Only `SystemAO` owns `ConfigurationStore`. Other actors request updates via `bus::publish<Signals::CONFIG_CHANGED_SIG>` (`ConfigurationSettingsEvt`), and `SystemAO` validates, persists to NVS, and broadcasts authoritative `CONFIG_LOADED_SIG`.
- **Consequences:**
  - Single source of truth for configuration.
  - `DisplayAO` blocks UI escape from `firstConfiguration` so settings cannot be mutated before `SystemAO` is `operational`.
