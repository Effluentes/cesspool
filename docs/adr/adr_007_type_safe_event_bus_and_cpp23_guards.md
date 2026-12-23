# ADR-007: Type-Safe Event Bus, `std::chrono` Ticks & Compile-Time Priority Guards

- **Status:** Accepted
- **Date:** 2026-12-23
- **Context:** Raw `Q_NEW` + `static_cast<QP::QSignal>` + `Q_EVT_CAST` allowed mismatched signal/payload types (UB), magic tick integers hid time units, and duplicate Active Object priorities only failed at runtime (`Q_onAssert`).
- **Decision:**
  1. Add `runtime/actors/common/EventBus.hh` with `EventTraits<Signals>` binding each signal to its exact event type and exposing `bus::publish<Sig>`, `bus::post<Sig>`, and `bus::subscribe<Sig>` using C++23 `std::to_underlying`.
  2. Add `runtime/actors/common/TimeTicks.hh` with `consteval toQpTicks(std::chrono::milliseconds)`.
  3. Constrain `SystemOrchestrator::ManagedActor` with `ActiveObjectType` concept (`std::derived_from<T, QP::QActive>`), configurable `QueueCapacity`/`StackSizeBytes` NTTPs, and `static_assert(arePrioritiesUnique<...>())`.
- **Consequences:** Signal/payload mismatches, invalid priorities, and time-unit mistakes are caught at compile time with zero runtime overhead.
