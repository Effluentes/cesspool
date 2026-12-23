#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace foundation::core
{
    // CRC-32 as defined by IEEE 802.3. Detects accidental damage, not manipulation.
    [[nodiscard]] constexpr std::uint32_t crc32(std::span<std::byte const> bytes) noexcept
    {
        std::uint32_t crc = 0xFFFFFFFFU;
        for (const auto byte : bytes)
        {
            crc ^= std::to_integer<std::uint32_t>(byte);
            for (std::uint8_t bit = 0U; bit < 8U; ++bit)
            {
                const bool carry = (crc & 1U) != 0U;
                crc >>= 1U;
                if (carry)
                {
                    crc ^= 0xEDB88320U;
                }
            }
        }
        return ~crc;
    }
} // namespace foundation::core
