#include <esp32/observability/MonotonicClock.hh>

#include <esp_timer.h>

namespace esp32::observability
{
    std::uint64_t MonotonicClock::nowUs() const noexcept
    {
        const auto now = esp_timer_get_time();
        return now > 0 ? static_cast<std::uint64_t>(now) : 0U;
    }
} // namespace esp32::observability
