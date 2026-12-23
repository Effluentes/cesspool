# Agent Instructions — `cesspool`

ESP32 (ESP-IDF 6.1.1; newest stable 6.x, never 7+) IoT firmware in **C++26** using **QP/C++ Active Objects (HSM)** and **Hexagonal Architecture**.

## Context Protocol (Save Tokens)
1. **Read `.ai/MEMORY.md` and `.ai/MAP.md` first** — do not run broad `Glob` or `explore` subagents to discover the codebase.
2. **Never read or edit** `managed_components/`, `build/`, or legacy `docs/QPCPP_REFACTORING*.md`.
3. For large files (`DisplayAO.cc`, `SystemAOHostTests.cc`), locate the symbol with `Grep` and read targeted line ranges (`offset`/`limit`).
4. Prefer IDE diagnostics (`ReadLints` via `clangd`/`compile_commands.json`) over running builds.
5. **Terse replies:** Do not echo full edited files in chat; summarize only changed files, symbols, and key decisions.
6. **Plan before >3 files:** For refactors touching more than 3 source files, present a brief file/interface plan first unless the user already authorized full execution.
7. Run targeted Catch2 tags when iterating (e.g., `./build/host-tests/bin/SystemAOHostTests "[screensaver]"`) instead of verbose full runs.
8. Read deep docs only when needed: `docs/README.md`, `docs/architecture/*.md`, `docs/backlog/improvements.md`, `docs/adr/README.md`, `.ai/journal/README.md`.

## Hard Invariants (Never Violate)
- **No unsolicited builds/tests:** NEVER run `idf.py build`, `cmake`, `ctest`, `idf.py host_tests`, or any compiler/build command unless the user explicitly requests it in the current turn (saves tokens; the user builds locally). Always state clearly when changes were not built/tested.
- **Dependency & wire freeze:** Never add new external dependencies (`FetchContent`, `idf_component.yml`), bump the pinned `qpcpp` commit, or modify binary wire/NVS schemas without user approval, bumping `schemaVersion`, and adding an ADR.
- **English only:** All code, comments, identifiers, docs, ADRs, journal entries, and commits must be in English (runtime UI string translations in `DisplayAO.cc` may include Polish).
- **Strict Hexagonal boundaries:** `cesspool/*` → `runtime/*` → `packages/*` ← `platforms/esp32/*`. `packages/` must never include QP/C++, FreeRTOS, or ESP-IDF headers.
- **Zero heap in steady state:** No `std::string`, `std::vector`, or `new` in runtime/domain hot paths. Use `FixedString`, two static QP pools (`smallPoolSto_` + `mediumPoolSto_`), and `observability::logs::Logger`.
- **QP/C++ safety:** Use `bus::publish<Sig>` / `bus::post<Sig>` / `bus::subscribe<Sig>` (`EventBus.hh`), `toQpTicks(std::chrono::milliseconds)` (`TimeTicks.hh`), and `std::to_underlying`. Never block in RTC steps; never self-`POST` in startup `Q_ENTRY_SIG`.
- **OpenTelemetry logging:** Never add `std::printf` (except inside panic `Q_onAssert`). Inject `observability::logs::LogEmitter` via constructors.
- **Persisted enums:** Append new values only before `count` in `Configuration.hh`; never reorder.
- **Naming:** A module is named after its content (no `common`, no repeated package name); code in `packages/<package>/<module>/` lives in namespace `<package>::<module>` (checked). Enumerators are `camelCase`; only QP signals are `UPPER_CASE_SIG`. Includes use `<...>` in this order: own header, project, standard library, third party.
- **Compiler cleanliness:** Clean under C++26 + `cmake/CompilerWarnings.cmake` (`-Werror`), `.clang-format`, and `.clang-tidy`.

## End-of-Task Sync
After substantive changes, add `.ai/journal/YYYY-MM-DD_<topic>.md` (link in `.ai/journal/README.md`), update `.ai/MEMORY.md` / `.ai/MAP.md` / `docs/backlog/improvements.md` if changed, and record structural decisions in `docs/adr/adr_NNN_<name>.md`.
