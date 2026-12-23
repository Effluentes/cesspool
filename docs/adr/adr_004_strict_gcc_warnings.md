# ADR-004: Strict GCC Warning Policy (`-Werror`)

- **Status:** Accepted
- **Date:** 2026-12-22 (commit `e78a07e`)
- **Context:** Implicit narrowing, unhandled enum cases, variable shadowing, and missing virtual destructors cause subtle embedded defects.
- **Decision:** Compile `packages/` and `runtime/` under C++23 with `cmake/CompilerWarnings.cmake` (`-Werror -Wall -Wextra -Wpedantic -Weffc++ -Wconversion -Wsign-conversion -Wswitch-enum`, etc.), marking third-party `qpcpp` includes as `SYSTEM`.
- **Consequences:** All project C++ code must remain 100% warning-clean.
