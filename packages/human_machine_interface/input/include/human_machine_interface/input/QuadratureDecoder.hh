#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace human_machine_interface::input
{
    // Decodes a rotary encoder with two outputs that are both high at rest, such as KY-040.
    // One mechanical step runs through four changes; clockwise, the clock falls first. Contact
    // bounce moves back and forth between two neighboring states and cancels itself out.
    class QuadratureDecoder final
    {
    public:
        enum class Step : std::int8_t
        {
            counterclockwise = -1,
            none = 0,
            clockwise = 1
        };

        // Call on every change of either output.
        [[nodiscard]] constexpr Step update(bool clockHigh, bool dataHigh) noexcept
        {
            const auto state = static_cast<std::uint8_t>((clockHigh ? 2U : 0U) | (dataHigh ? 1U : 0U));
            position_ = static_cast<std::int8_t>(position_ + CHANGES[(state_ * 4U) + state]);
            state_ = state;
            if (state != REST)
            {
                return Step::none;
            }

            const auto position = position_;
            position_ = 0;
            // Two of four changes are enough: a slow reader may have missed the others.
            if (position >= MINIMUM_CHANGES)
            {
                return Step::clockwise;
            }
            return position <= -MINIMUM_CHANGES ? Step::counterclockwise : Step::none;
        }

    private:
        static constexpr std::uint8_t REST = 3U;
        static constexpr std::int8_t MINIMUM_CHANGES = 2;

        // Index: previous state * 4 + new state, where a state is clock * 2 + data. Clockwise the
        // states are 3, 1, 0, 2, 3. A change of both outputs at once has no direction.
        static constexpr std::array<std::int8_t, 16U> CHANGES{
            0, -1, 1, 0,  //
            1, 0, 0, -1,  //
            -1, 0, 0, 1,  //
            0, 1, -1, 0};

        std::uint8_t state_{REST};
        std::int8_t position_{0};
    };
} // namespace human_machine_interface::input
