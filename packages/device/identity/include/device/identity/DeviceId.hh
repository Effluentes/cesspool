#pragma once

#include <foundation/core/FixedString.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace device::identity
{
    inline constexpr std::size_t MAX_DEVICE_ID_LENGTH = 32U;
    using DeviceId = foundation::core::FixedString<MAX_DEVICE_ID_LENGTH>;

    inline constexpr std::size_t HARDWARE_ADDRESS_SIZE = 6U;

    // "cesspool-" followed by the hardware address in lowercase hex. A public label, not a secret.
    [[nodiscard]] constexpr DeviceId makeDeviceId(
        std::span<std::uint8_t const, HARDWARE_ADDRESS_SIZE> hardwareAddress) noexcept
    {
        constexpr std::string_view PREFIX = "cesspool-";
        constexpr std::string_view HEX_DIGITS = "0123456789abcdef";
        constexpr std::size_t LENGTH = PREFIX.size() + (2U * HARDWARE_ADDRESS_SIZE);
        static_assert(LENGTH <= DeviceId::capacity());

        std::array<char, LENGTH> text{};
        auto output = std::copy(PREFIX.begin(), PREFIX.end(), text.begin());
        for (const auto octet : hardwareAddress)
        {
            *output++ = HEX_DIGITS[(octet >> 4U)];
            *output++ = HEX_DIGITS[(octet & 0x0FU)];
        }

        DeviceId id{};
        (void)id.assign(std::string_view{text.data(), text.size()});
        return id;
    }
} // namespace device::identity
