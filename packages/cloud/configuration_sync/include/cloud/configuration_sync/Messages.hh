#pragma once

#include <configuration/configuration/Configuration.hh>
#include <configuration/rnd_flags/FlagOverrides.hh>

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace cloud
{
    inline constexpr std::size_t MAX_DEVICE_ID_LENGTH = 32U;
    inline constexpr std::size_t MAX_CLAIM_CODE_LENGTH = 8U;

    using DeviceId = foundation::FixedString<MAX_DEVICE_ID_LENGTH>;
    using ClaimCode = foundation::FixedString<MAX_CLAIM_CODE_LENGTH>;

    struct ConfigurationRequest
    {
        // Display label only. It is public and must not be used to authenticate the device.
        DeviceId deviceId{};
        // 0 means "no server configuration applied since boot".
        std::uint32_t knownRevision{0U};
    };

    // Wire values: append only, never reorder.
    enum class ResponseKind : std::uint8_t
    {
        awaitingClaim = 0,
        configured,
        notModified
    };

    struct ConfigurationResponse
    {
        ResponseKind kind{ResponseKind::notModified};
        std::uint32_t revision{0U};
        std::uint16_t pollSeconds{60U};
        configuration::UserPreferences preferences{};
        ClaimCode claimCode{};
        // Complete list, sent with every response; see rnd_flags.yaml.
        configuration::rnd::FlagOverrides flags{};
    };

    static_assert(std::is_trivially_copyable_v<ConfigurationRequest>);
    static_assert(std::is_trivially_copyable_v<ConfigurationResponse>);
} // namespace cloud
