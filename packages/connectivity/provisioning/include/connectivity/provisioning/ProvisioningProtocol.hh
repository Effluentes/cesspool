#pragma once

#include <configuration/settings/Configuration.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>

// Platform-neutral GATT payloads exchanged with the phone application.
// Write side (command) and read side (status) are deliberately separate models.
namespace connectivity::provisioning
{
    using WifiCredentials = configuration::settings::WifiConfiguration;

    inline constexpr std::uint8_t PROTOCOL_VERSION = 2U;

    // 128-bit UUID in Bluetooth byte order (least significant byte first).
    using Uuid128 = std::array<std::uint8_t, 16U>;

    // 7d2f00XX-5c1b-4e6a-9b0e-3a64c1f0b7e5
    [[nodiscard]] consteval Uuid128 attributeUuid(std::uint8_t id) noexcept
    {
        return {0xE5U, 0xB7U, 0xF0U, 0xC1U, 0x64U, 0x3AU, 0x0EU, 0x9BU,
                0x6AU, 0x4EU, 0x1BU, 0x5CU, id, 0x00U, 0x2FU, 0x7DU};
    }

    inline constexpr Uuid128 SERVICE_UUID = attributeUuid(0x01U);
    // Write with response, encrypted and authenticated link required.
    inline constexpr Uuid128 COMMAND_UUID = attributeUuid(0x02U);
    // Read and notify, encrypted and authenticated link required.
    inline constexpr Uuid128 STATUS_UUID = attributeUuid(0x03U);

    enum class CommandOpcode : std::uint8_t
    {
        provision = 1
    };

    // Wire values: append only, never reorder.
    enum class ProvisioningPhase : std::uint8_t
    {
        unavailable = 0,
        advertising,
        awaitingCredentials,
        connecting,
        saving,
        completed
    };

    // Wire values: append only, never reorder.
    enum class ProvisioningError : std::uint8_t
    {
        none = 0,
        malformedCommand,
        unsupportedVersion,
        invalidSsid,
        invalidPassword,
        authenticationFailed,
        accessPointNotFound,
        connectionFailed,
        storageFailure,
        busy,
        invalidServerUrl
    };

    struct ProvisionCommand
    {
        std::uint8_t requestId{0U};
        WifiCredentials credentials{};
        // Optional; empty selects the server built into the firmware, if there is one.
        configuration::settings::ServerUrl serverUrl{};
    };

    // Query-side read model, exposed as a readable and notifiable characteristic.
    struct ProvisioningStatus
    {
        ProvisioningPhase phase{ProvisioningPhase::unavailable};
        ProvisioningError error{ProvisioningError::none};
        std::uint8_t requestId{0U};
        std::uint8_t attempt{0U};
    };

    static_assert(std::is_trivially_copyable_v<ProvisionCommand>);
    static_assert(std::is_trivially_copyable_v<ProvisioningStatus>);

    // Command: version, opcode, requestId, ssidLength, passwordLength, serverUrlLength,
    //          ssid, password, serverUrl.
    inline constexpr std::size_t COMMAND_HEADER_SIZE = 6U;
    inline constexpr std::size_t MAX_COMMAND_SIZE =
        COMMAND_HEADER_SIZE + configuration::settings::MAX_WIFI_SSID_LENGTH + configuration::settings::MAX_WIFI_PASSWORD_LENGTH +
        configuration::settings::MAX_SERVER_URL_LENGTH;

    // Status: version, phase, error, requestId, attempt.
    inline constexpr std::size_t STATUS_SIZE = 5U;
    using EncodedStatus = std::array<std::byte, STATUS_SIZE>;

    [[nodiscard]] constexpr bool isValidSsid(std::string_view ssid) noexcept
    {
        return !ssid.empty() && ssid.size() <= configuration::settings::MAX_WIFI_SSID_LENGTH;
    }

    // Open network, WPA2/WPA3 passphrase (8..63 printable ASCII) or raw 64-digit hex PSK.
    [[nodiscard]] constexpr bool isValidPassword(std::string_view password) noexcept
    {
        if (password.empty())
        {
            return true;
        }
        if (password.size() == configuration::settings::MAX_WIFI_PASSWORD_LENGTH)
        {
            return std::ranges::all_of(
                password,
                [](char ch) noexcept
                {
                    return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F');
                });
        }
        return password.size() >= 8U && password.size() < configuration::settings::MAX_WIFI_PASSWORD_LENGTH &&
               std::ranges::all_of(password, [](char ch) noexcept { return ch >= ' ' && ch <= '~'; });
    }

    [[nodiscard]] constexpr std::expected<ProvisionCommand, ProvisioningError> decodeCommand(
        std::span<std::byte const> frame) noexcept
    {
        if (frame.size() < COMMAND_HEADER_SIZE || frame.size() > MAX_COMMAND_SIZE)
        {
            return std::unexpected(ProvisioningError::malformedCommand);
        }
        if (std::to_integer<std::uint8_t>(frame[0U]) != PROTOCOL_VERSION)
        {
            return std::unexpected(ProvisioningError::unsupportedVersion);
        }
        if (std::to_integer<std::uint8_t>(frame[1U]) != std::to_underlying(CommandOpcode::provision))
        {
            return std::unexpected(ProvisioningError::malformedCommand);
        }

        const auto ssidLength = std::to_integer<std::size_t>(frame[3U]);
        const auto passwordLength = std::to_integer<std::size_t>(frame[4U]);
        const auto serverUrlLength = std::to_integer<std::size_t>(frame[5U]);
        if (frame.size() != COMMAND_HEADER_SIZE + ssidLength + passwordLength + serverUrlLength)
        {
            return std::unexpected(ProvisioningError::malformedCommand);
        }

        std::array<char, MAX_COMMAND_SIZE> text{};
        const auto body = frame.subspan(COMMAND_HEADER_SIZE);
        std::ranges::transform(
            body, text.begin(), [](std::byte value) noexcept { return std::to_integer<char>(value); });
        const std::string_view ssid{text.data(), ssidLength};
        const std::string_view password{text.data() + ssidLength, passwordLength};
        const std::string_view serverUrl{text.data() + ssidLength + passwordLength, serverUrlLength};

        ProvisionCommand command{};
        command.requestId = std::to_integer<std::uint8_t>(frame[2U]);
        if (!isValidSsid(ssid) || !command.credentials.ssid.assign(ssid))
        {
            return std::unexpected(ProvisioningError::invalidSsid);
        }
        if (!isValidPassword(password) || !command.credentials.password.assign(password))
        {
            return std::unexpected(ProvisioningError::invalidPassword);
        }
        if ((!serverUrl.empty() && !configuration::settings::isValidServerUrl(serverUrl)) ||
            !command.serverUrl.assign(serverUrl))
        {
            return std::unexpected(ProvisioningError::invalidServerUrl);
        }
        return command;
    }

    // Reference encoder for the phone application, the simulator and tests.
    // Returns the number of bytes written, or 0 when the buffer is too small.
    [[nodiscard]] constexpr std::size_t encodeCommand(
        ProvisionCommand const &command, std::span<std::byte> output) noexcept
    {
        const auto ssid = command.credentials.ssid.view();
        const auto password = command.credentials.password.view();
        const auto serverUrl = command.serverUrl.view();
        const auto size = COMMAND_HEADER_SIZE + ssid.size() + password.size() + serverUrl.size();
        if (output.size() < size)
        {
            return 0U;
        }

        output[0U] = std::byte{PROTOCOL_VERSION};
        output[1U] = std::byte{std::to_underlying(CommandOpcode::provision)};
        output[2U] = std::byte{command.requestId};
        output[3U] = static_cast<std::byte>(ssid.size());
        output[4U] = static_cast<std::byte>(password.size());
        output[5U] = static_cast<std::byte>(serverUrl.size());

        const auto toByte = [](char ch) noexcept { return static_cast<std::byte>(ch); };
        const auto body = output.subspan(COMMAND_HEADER_SIZE);
        std::ranges::transform(ssid, body.begin(), toByte);
        std::ranges::transform(password, body.subspan(ssid.size()).begin(), toByte);
        std::ranges::transform(serverUrl, body.subspan(ssid.size() + password.size()).begin(), toByte);
        return size;
    }

    [[nodiscard]] constexpr EncodedStatus encodeStatus(ProvisioningStatus const &status) noexcept
    {
        return {
            std::byte{PROTOCOL_VERSION},
            std::byte{std::to_underlying(status.phase)},
            std::byte{std::to_underlying(status.error)},
            std::byte{status.requestId},
            std::byte{status.attempt}};
    }
} // namespace connectivity::provisioning
