# 2026-12-23 — First Green Build, Host Test Run & README Rewrite (uncommitted, on top of `7edd7f8`)

## Changes
- `EventBus.hh`: marked `sender` as `[[maybe_unused]]` in all `publish` / `post` overloads. Without `Q_SPY`, the QP `PUBLISH` / `POST` macros discard the sender argument, which tripped `-Werror=unused-parameter`.
- `runtime/actors/common/CMakeLists.txt`: `actors::common` now links `configuration::configuration`, because its public header `ConfigurationSettingsEvt.hh` includes `Configuration.hh`. This fixes the missing include in `WiFiAO`.
- `run_host_tests.sh`: converted CRLF to LF; bash rejected `set -euo pipefail\r`.
- `README.md`: rewritten to describe the actual project; removed outdated STM32, CRTP and `components/` content.
- `.devcontainer/`: added Node.js (required by editor hooks), clang-format, clang-tidy, gdb, graphviz, ripgrep and file; exposed Espressif's clangd at a stable path; added `post-create.sh` and a custom `.bashrc` (prompt with git branch and command duration, ESP-IDF environment).
- Pinned the dev container to ESP-IDF `v6.1.1`, the newest stable 6.x release (`latest` had moved to 6.3-dev); added g++-14 for C++26 host tests and set `.clang-format` to `Standard: Latest`, which older clang-format versions accept.
- `packages/observability/README.MD`: translated from Polish to English.
- `.gitattributes`: enforced LF and normalized the working tree; `managed_components/` is excluded from conversion.
- `docs/architecture/01_overview_and_boot.md`: refreshed C++ standard, logging and `ProvisioningAO` sizes.

## Verification
- `idf.py build`: success, `cesspool.bin` is `0x41550` bytes (74% of the app partition free).
- `bash runtime/actors/system_ao/tests/run_host_tests.sh`: 17/17 tests passed.
- Not flashed or run on hardware / Wokwi.

## Next step
- Rebuild the dev container, then repeat the firmware build and host tests: the results above come from ESP-IDF 6.3-dev (GCC 16) and host GCC 15, not from the newly pinned 6.1.1 image (GCC 15 and host GCC 14).
- Commit the `dependencies.lock` update that the first build on 6.1.1 will produce.
- Translate the remaining Polish notes in `docs/view` (excluded from agents by `.cursorignore`).
- Continue with `docs/backlog/improvements.md` (`P1-5`, `P2-3`, `P2-2`, `P2-6`, `P2-4`).
