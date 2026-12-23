#pragma once

#include <configuration/configuration/Configuration.hh>

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace cloud
{
    inline constexpr std::size_t MAX_DEVICE_ID_LENGTH = 32U;
    inline constexpr std::size_t MAX_CLAIM_CODE_LENGTH = 8U;

    using DeviceId = configuration::FixedString<MAX_DEVICE_ID_LENGTH>;
    using ClaimCode = configuration::FixedString<MAX_CLAIM_CODE_LENGTH>;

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

    struct RemoteSettings
    {
        configuration::Language language{configuration::Language::english};
        configuration::ScreensaverScreen screensaverScreen{configuration::ScreensaverScreen::disabled};
        configuration::HomeScreen homeScreen{configuration::HomeScreen::tank_level};

        [[nodiscard]] constexpr bool operator==(RemoteSettings const &) const noexcept = default;
    };

    struct ConfigurationResponse
    {
        ResponseKind kind{ResponseKind::notModified};
        std::uint32_t revision{0U};
        std::uint16_t pollSeconds{60U};
        RemoteSettings settings{};
        ClaimCode claimCode{};
    };

    static_assert(std::is_trivially_copyable_v<ConfigurationRequest>);
    static_assert(std::is_trivially_copyable_v<ConfigurationResponse>);
} // namespace cloud
