#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>

namespace configuration::rnd_flags
{
    // Raw request from the server; not validated yet, the flag may be unknown to this firmware.
    struct FlagOverride
    {
        std::uint8_t id{0U};
        std::uint8_t value{0U};
        std::uint16_t remainingSeconds{0U}; // Zero leaves the limit to the device.

        [[nodiscard]] constexpr bool operator==(FlagOverride const &) const noexcept = default;
    };

    // All overrides that are active on the server. A missing flag has its default value.
    class FlagOverrides final
    {
    public:
        static constexpr std::size_t CAPACITY = 16U;

        constexpr bool add(FlagOverride const &item) noexcept
        {
            if (count_ == CAPACITY)
            {
                return false;
            }
            items_[count_] = item;
            ++count_;
            return true;
        }

        [[nodiscard]] constexpr std::span<FlagOverride const> items() const noexcept
        {
            return std::span{items_}.first(count_);
        }

    private:
        std::array<FlagOverride, CAPACITY> items_{};
        std::uint8_t count_{0U};
    };

    static_assert(std::is_trivially_copyable_v<FlagOverrides>);
    static_assert(std::is_trivially_destructible_v<FlagOverrides>);
} // namespace configuration::rnd_flags
