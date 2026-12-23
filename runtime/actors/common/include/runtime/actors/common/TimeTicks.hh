#pragma once

#include <chrono>
#include <qpcpp.hpp>

namespace runtime::actors
{
    // System tick period is 1 ms (configured in esp_timer "qp_tick").
    inline constexpr std::chrono::milliseconds QP_TICK_PERIOD{1};

    [[nodiscard]] consteval QP::QTimeEvtCtr toQpTicks(std::chrono::milliseconds duration) noexcept
    {
        static_assert(QP_TICK_PERIOD.count() == 1, "Update tick conversion if QP_TICK_PERIOD changes");
        return static_cast<QP::QTimeEvtCtr>(duration.count());
    }
} // namespace runtime::actors
