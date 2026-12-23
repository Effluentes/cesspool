#pragma once

#include <observability/logs/Concepts.hh>

#include <cstdint>

namespace esp32::observability
{
    // Microseconds since boot.
    class MonotonicClock final
    {
    public:
        [[nodiscard]] std::uint64_t nowUs() const noexcept;
    };

    static_assert(::observability::logs::MonotonicClock<MonotonicClock>);
} // namespace esp32::observability
