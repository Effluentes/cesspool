#pragma once

#include <cstdint>

namespace human_machine_interface::input
{
    // Turns periodic samples of a mechanical button into one report per press. A new level counts
    // after STABLE_SAMPLES further equal samples, about 30 ms when sampled every 10 ms.
    class ButtonDebouncer final
    {
    public:
        static constexpr std::uint8_t STABLE_SAMPLES = 3U;

        // Returns true once, when a press has become stable.
        [[nodiscard]] constexpr bool sample(bool down) noexcept
        {
            if (down != candidateDown_)
            {
                candidateDown_ = down;
                equalSamples_ = 0U;
                return false;
            }
            if (equalSamples_ < STABLE_SAMPLES)
            {
                ++equalSamples_;
            }
            if (equalSamples_ < STABLE_SAMPLES || candidateDown_ == stableDown_)
            {
                return false;
            }
            stableDown_ = candidateDown_;
            return stableDown_;
        }

    private:
        bool stableDown_{false};
        bool candidateDown_{false};
        std::uint8_t equalSamples_{0U};
    };
} // namespace human_machine_interface::input
