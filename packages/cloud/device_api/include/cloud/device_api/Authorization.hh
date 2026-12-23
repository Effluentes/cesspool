#pragma once

#include <device/identity/DeviceCredential.hh>
#include <foundation/core/FixedString.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <string_view>

namespace cloud::device_api
{
    inline constexpr std::string_view AUTHORIZATION_SCHEME = "Bearer ";

    using AuthorizationHeader =
        foundation::core::FixedString<AUTHORIZATION_SCHEME.size() + (2U * device::identity::DeviceCredential::SIZE)>;

    // "Bearer " followed by the credential in lowercase hex. The server must store only a
    // SHA-256 hash of the credential and identify the device by it, never by the device ID.
    [[nodiscard]] constexpr AuthorizationHeader makeAuthorization(
        device::identity::DeviceCredential const &credential) noexcept
    {
        constexpr std::string_view HEX_DIGITS = "0123456789abcdef";

        std::array<char, AuthorizationHeader::capacity()> text{};
        auto output = std::copy(AUTHORIZATION_SCHEME.begin(), AUTHORIZATION_SCHEME.end(), text.begin());
        for (const auto value : credential.bytes)
        {
            *output++ = HEX_DIGITS[(value >> 4U)];
            *output++ = HEX_DIGITS[(value & 0x0FU)];
        }

        AuthorizationHeader header{};
        (void)header.assign(std::string_view{text.data(), text.size()});
        return header;
    }
} // namespace cloud::device_api
