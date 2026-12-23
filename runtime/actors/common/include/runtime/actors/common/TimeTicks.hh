#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <limits>

#include <qpcpp.hpp>

namespace runtime::actors
{
    // System tick period is 1 ms (configured in esp_timer "qp_tick").
    inline constexpr std::chrono::milliseconds QP_TICK_PERIOD{1};

    // The ESP32 port uses 16-bit time-event counters while the POSIX port uses 32-bit ones.
    // The narrower limit applies everywhere so host tests cannot hide a truncated timer.
    inline constexpr std::chrono::milliseconds MAX_TIMER_DURATION{std::numeric_limits<std::uint16_t>::max()};

    // Intentionally undefined: reaching it in a consteval context is a compile-time error.
    void timerDurationOutOfRange();

    [[nodiscard]] consteval QP::QTimeEvtCtr toQpTicks(std::chrono::milliseconds duration)
    {
        static_assert(QP_TICK_PERIOD.count() == 1, "Update tick conversion if QP_TICK_PERIOD changes");
        if (duration < QP_TICK_PERIOD || duration > MAX_TIMER_DURATION)
        {
            timerDurationOutOfRange();
        }
        return static_cast<QP::QTimeEvtCtr>(duration.count());
    }

    // Run-time counterpart for computed delays; clamps to the armable range.
    [[nodiscard]] constexpr QP::QTimeEvtCtr clampToQpTicks(std::chrono::milliseconds duration) noexcept
    {
        return static_cast<QP::QTimeEvtCtr>(
            std::clamp(duration, QP_TICK_PERIOD, MAX_TIMER_DURATION).count());
    }
} // namespace runtime::actors
