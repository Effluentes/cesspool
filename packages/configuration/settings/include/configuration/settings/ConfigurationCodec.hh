#pragma once

#include <configuration/settings/Configuration.hh>
#include <configuration/settings/interface/ConfigReader.hh>
#include <configuration/settings/interface/ConfigWriter.hh>
#include <foundation/core/Crc32.hh>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>

namespace configuration::settings::codec
{
    inline constexpr std::uint32_t CONFIGURATION_MAGIC = 0x4353504CU; // "CSPL"
    inline constexpr std::uint16_t CONFIGURATION_SCHEMA_VERSION = 6U;
    inline constexpr std::uint16_t LEGACY_SCHEMA_VERSION_5 = 5U;

    struct PersistedConfigurationPayload
    {
        std::uint32_t magic{CONFIGURATION_MAGIC};
        std::uint16_t schemaVersion{CONFIGURATION_SCHEMA_VERSION};
        std::uint8_t language{0U};
        std::uint8_t screensaverScreen{0U};
        std::uint8_t homeScreen{0U};
        std::uint8_t ssidLength{0U};
        std::uint8_t passwordLength{0U};
        std::uint8_t serverUrlLength{0U};
        std::array<char, MAX_WIFI_SSID_LENGTH> ssid{};
        std::array<char, MAX_WIFI_PASSWORD_LENGTH> password{};
        std::array<char, MAX_SERVER_URL_LENGTH> serverUrl{};
        std::array<std::uint8_t, device::identity::DeviceCredential::SIZE> deviceCredential{};
    };

    struct PersistedConfigurationBlob
    {
        PersistedConfigurationPayload payload{};
        std::uint32_t crc32{0U};
    };

    // Schema 5 is a strict prefix of schema 6: serverUrlLength was a reserved zero byte and
    // the CRC directly followed the password.
    inline constexpr std::size_t LEGACY_PAYLOAD_SIZE_5 = 108U;
    inline constexpr std::size_t LEGACY_BLOB_SIZE_5 = LEGACY_PAYLOAD_SIZE_5 + sizeof(std::uint32_t);

    static_assert(
        sizeof(PersistedConfigurationPayload) ==
        LEGACY_PAYLOAD_SIZE_5 + MAX_SERVER_URL_LENGTH + device::identity::DeviceCredential::SIZE);
    static_assert(sizeof(PersistedConfigurationBlob) == sizeof(PersistedConfigurationPayload) + 4U);
    static_assert(std::is_trivially_copyable_v<PersistedConfigurationPayload>);
    static_assert(std::is_trivially_copyable_v<PersistedConfigurationBlob>);
    static_assert(std::is_trivially_destructible_v<PersistedConfigurationBlob>);

    [[nodiscard]] constexpr std::uint32_t computePayloadCrc32(
        PersistedConfigurationPayload const &payload) noexcept
    {
        const auto bytes = std::bit_cast<std::array<std::byte, sizeof(PersistedConfigurationPayload)>>(payload);
        return foundation::core::crc32(bytes);
    }

    [[nodiscard]] constexpr std::expected<PersistedConfigurationBlob, interface::ConfigWriterError>
    encode(Configuration const &configuration) noexcept
    {
        if (!isValid(configuration))
        {
            return std::unexpected(interface::ConfigWriterError::invalidArgument);
        }

        PersistedConfigurationBlob blob{};
        blob.payload.magic = CONFIGURATION_MAGIC;
        blob.payload.schemaVersion = CONFIGURATION_SCHEMA_VERSION;
        blob.payload.language = std::to_underlying(configuration.preferences.language);
        blob.payload.screensaverScreen = std::to_underlying(configuration.preferences.screensaverScreen);
        blob.payload.homeScreen = std::to_underlying(configuration.preferences.homeScreen);
        blob.payload.ssidLength = static_cast<std::uint8_t>(configuration.wifi.ssid.size());
        blob.payload.passwordLength = static_cast<std::uint8_t>(configuration.wifi.password.size());
        blob.payload.serverUrlLength = static_cast<std::uint8_t>(configuration.serverUrl.size());

        const auto ssidView = configuration.wifi.ssid.view();
        const auto passwordView = configuration.wifi.password.view();
        std::copy(ssidView.begin(), ssidView.end(), blob.payload.ssid.begin());
        std::copy(passwordView.begin(), passwordView.end(), blob.payload.password.begin());
        const auto serverUrlView = configuration.serverUrl.view();
        std::copy(serverUrlView.begin(), serverUrlView.end(), blob.payload.serverUrl.begin());
        blob.payload.deviceCredential = configuration.deviceCredential.bytes;

        blob.crc32 = computePayloadCrc32(blob.payload);
        return blob;
    }

    [[nodiscard]] constexpr std::expected<Configuration, interface::ConfigReaderError>
    decode(PersistedConfigurationBlob const &blob) noexcept
    {
        using Error = interface::ConfigReaderError;

        if (blob.crc32 != computePayloadCrc32(blob.payload))
        {
            return std::unexpected(Error::invalidFormat);
        }

        const auto &payload = blob.payload;
        if (payload.magic != CONFIGURATION_MAGIC ||
            payload.schemaVersion != CONFIGURATION_SCHEMA_VERSION ||
            payload.ssidLength > MAX_WIFI_SSID_LENGTH ||
            payload.passwordLength > MAX_WIFI_PASSWORD_LENGTH ||
            payload.serverUrlLength > MAX_SERVER_URL_LENGTH)
        {
            return std::unexpected(Error::invalidFormat);
        }

        Configuration configuration{};
        configuration.preferences.language = static_cast<Language>(payload.language);
        configuration.preferences.screensaverScreen =
            static_cast<ScreensaverScreen>(payload.screensaverScreen);
        configuration.preferences.homeScreen = static_cast<HomeScreen>(payload.homeScreen);
        configuration.deviceCredential.bytes = payload.deviceCredential;

        if (!configuration.wifi.ssid.assign(
                std::string_view{payload.ssid.data(), payload.ssidLength}) ||
            !configuration.wifi.password.assign(
                std::string_view{payload.password.data(), payload.passwordLength}) ||
            !configuration.serverUrl.assign(
                std::string_view{payload.serverUrl.data(), payload.serverUrlLength}) ||
            !isValid(configuration))
        {
            return std::unexpected(Error::invalidFormat);
        }

        return configuration;
    }

    namespace detail
    {
        // Verifies the original record, then re-seals it as schema 6 without a server address
        // or credential; SystemAO generates the missing credential.
        [[nodiscard]] constexpr std::expected<Configuration, interface::ConfigReaderError>
        decodeSchema5(std::span<std::byte const> rawBytes) noexcept
        {
            constexpr auto INVALID = interface::ConfigReaderError::invalidFormat;

            std::array<std::byte, sizeof(std::uint32_t)> storedCrc{};
            std::ranges::copy(rawBytes.last(storedCrc.size()), storedCrc.begin());
            const auto payloadBytes = rawBytes.first(LEGACY_PAYLOAD_SIZE_5);
            if (std::bit_cast<std::uint32_t>(storedCrc) != foundation::core::crc32(payloadBytes))
            {
                return std::unexpected(INVALID);
            }

            std::array<std::byte, sizeof(PersistedConfigurationPayload)> extended{};
            std::ranges::copy(payloadBytes, extended.begin());
            PersistedConfigurationBlob blob{};
            blob.payload = std::bit_cast<PersistedConfigurationPayload>(extended);
            if (blob.payload.schemaVersion != LEGACY_SCHEMA_VERSION_5)
            {
                return std::unexpected(INVALID);
            }
            blob.payload.schemaVersion = CONFIGURATION_SCHEMA_VERSION;
            blob.payload.serverUrlLength = 0U;
            blob.crc32 = computePayloadCrc32(blob.payload);
            return decode(blob);
        }
    } // namespace detail

    [[nodiscard]] constexpr std::expected<Configuration, interface::ConfigReaderError>
    decode(std::span<std::byte const> rawBytes) noexcept
    {
        if (rawBytes.size() == LEGACY_BLOB_SIZE_5)
        {
            return detail::decodeSchema5(rawBytes);
        }
        if (rawBytes.size() != sizeof(PersistedConfigurationBlob))
        {
            return std::unexpected(interface::ConfigReaderError::invalidFormat);
        }

        std::array<std::byte, sizeof(PersistedConfigurationBlob)> alignedBytes{};
        std::copy(rawBytes.begin(), rawBytes.end(), alignedBytes.begin());
        const auto blob = std::bit_cast<PersistedConfigurationBlob>(alignedBytes);
        return decode(blob);
    }
} // namespace configuration::settings::codec
