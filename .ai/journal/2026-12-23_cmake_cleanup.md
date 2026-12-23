# 2026-12-23 — CMake Cleanup (uncommitted, on top of `f6f41f8`)

## Changes
- One `CMakeLists.txt` per library built with `cesspool_add_library()`; removed the copied blocks, the implicit `NAME` / `PACKAGE_NAME` / `MODULE_NAME` variables and `aux_source_directory`.
- Warnings are the interface target `cesspool::warnings`, linked `PRIVATE`, instead of global options.
- QP/C++ is pinned once in `cmake/QpCpp.cmake` and shared by the firmware and the host tests; the forced `sys/types.h` include is now a usage requirement of `qpcpp`.
- ESP-IDF components link `packages/` targets instead of listing their include paths.
- Corrected dependencies: `system_ao` no longer links `provisioning_ao`; `app` exposes `system_orchestrator`, which its header includes.
- Tests are added next to their library (`CESSPOOL_BUILD_TESTS`); minimum CMake version is 3.25, because C++26 needs it.
- Removed eight empty `CMakeLists.txt` stubs and the unused Debug / Release flag sets.

## Verification
- Static checks only. CMake was not run: neither the firmware nor the host tests were configured or built.

## Finding, not changed
- `runtime/` and `qpcpp` are compiled for the ESP32 without any `-O` flag, because `CMAKE_BUILD_TYPE` is empty and the ESP-IDF optimization level applies only to its own components (`-Og`).

## Next step
- `idf.py build`, `idf.py host_tests`, simulator build; then decide about optimization of `runtime/`.
