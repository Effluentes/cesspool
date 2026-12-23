#pragma once

#include <configuration/rnd_flags/FlagOverrides.hh>
#include <configuration/settings/Configuration.hh>
#include <device/identity/DeviceId.hh>
#include <foundation/core/FixedString.hh>

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace cloud::device_api
{
    inline constexpr std::size_t MAX_CLAIM_CODE_LENGTH = 8U;

    using ClaimCode = foundation::core::FixedString<MAX_CLAIM_CODE_LENGTH>;

    struct ConfigurationRequest
    {
        // Display label only. It is public and must not be used to authenticate the device.
        device::identity::DeviceId deviceId{};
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
        configuration::settings::UserPreferences preferences{};
        ClaimCode claimCode{};
        // Complete list, sent with every response; see rnd_flags.yaml.
        configuration::rnd_flags::FlagOverrides flags{};
    };

    static_assert(std::is_trivially_copyable_v<ConfigurationRequest>);
    static_assert(std::is_trivially_copyable_v<ConfigurationResponse>);
} // namespace cloud::device_api
