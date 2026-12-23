#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>

namespace foundation::core
{
    // Exponential backoff with "equal jitter": each delay falls in [ceiling / 2, ceiling].
    // Jitter keeps a fleet from reconnecting in lockstep after a shared outage.
    class ExponentialBackoff final
    {
    public:
        constexpr ExponentialBackoff(
            std::chrono::milliseconds initial, std::chrono::milliseconds maximum) noexcept
            : initial_{initial},
              maximum_{maximum}
        {
        }

        constexpr void reset() noexcept
        {
            exponent_ = 0U;
        }

        [[nodiscard]] constexpr std::chrono::milliseconds next(std::uint32_t entropy) noexcept
        {
            const auto ceiling = std::min(maximum_, initial_ * (std::int64_t{1} << exponent_));
            if (exponent_ < MAX_EXPONENT)
            {
                ++exponent_;
            }
            const auto half = ceiling / 2;
            return half + std::chrono::milliseconds{std::int64_t{entropy} % (half.count() + 1)};
        }

    private:
        static constexpr std::uint8_t MAX_EXPONENT = 16U;

        std::chrono::milliseconds initial_;
        std::chrono::milliseconds maximum_;
        std::uint8_t exponent_{0U};
    };
} // namespace foundation::core
