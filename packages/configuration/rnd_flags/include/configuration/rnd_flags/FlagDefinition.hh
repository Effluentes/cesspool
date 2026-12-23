#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <span>
#include <string_view>

namespace configuration::rnd_flags
{
    // One flag from rnd_flags.yaml. Values are the numbers used on the wire.
    struct FlagDefinition
    {
        std::uint8_t id{0U};
        std::string_view name{};
        std::uint8_t defaultValue{0U};
        std::span<std::uint8_t const> allowedValues{};
        std::chrono::seconds expiresAfter{0}; // Zero means never.

        [[nodiscard]] constexpr bool accepts(std::uint8_t value) const noexcept
        {
            return std::ranges::find(allowedValues, value) != allowedValues.end();
        }
    };
} // namespace configuration::rnd_flags
