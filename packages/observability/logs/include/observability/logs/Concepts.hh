#pragma once

#include <concepts>
#include <cstdint>

#include "observability/logs/LogRecord.hh"

namespace observability::logs
{
    // Hot-path log sink contract: must never block, allocate, or throw.
    template <typename S>
    concept LogSink = requires(S &sink, LogRecord const &record) {
        { sink.write(record) } noexcept;
    };

    template <typename C>
    concept MonotonicClock = requires(C const &clock) {
        { clock.nowUs() } noexcept -> std::same_as<std::uint64_t>;
    };

    // Platform-injected critical section (PRIMASK / portENTER_CRITICAL / std::mutex).
    template <typename C>
    concept CriticalSection = requires(C &cs, std::uint32_t key) {
        { cs.enter() } noexcept -> std::same_as<std::uint32_t>;
        { cs.exit(key) } noexcept;
    };
} // namespace observability::logs
