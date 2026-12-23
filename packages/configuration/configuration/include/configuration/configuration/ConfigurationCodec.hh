#pragma once

#include <configuration/configuration/Configuration.hh>
#include <configuration/configuration/interface/ConfigReader.hh>
#include <configuration/configuration/interface/ConfigWriter.hh>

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

namespace configuration::codec
{
    inline constexpr std::uint32_t CONFIGURATION_MAGIC = 0x4353504CU; // "CSPL"
    inline constexpr std::uint16_t CONFIGURATION_SCHEMA_VERSION = 5U;

    struct PersistedConfigurationPayload
    {
        std::uint32_t magic{CONFIGURATION_MAGIC};
        std::uint16_t schemaVersion{CONFIGURATION_SCHEMA_VERSION};
        std::uint8_t language{0U};
        std::uint8_t screensaverScreen{0U};
        std::uint8_t homeScreen{0U};
        std::uint8_t ssidLength{0U};
        std::uint8_t passwordLength{0U};
        std::uint8_t reserved{0U};
        std::array<char, MAX_WIFI_SSID_LENGTH> ssid{};
        std::array<char, MAX_WIFI_PASSWORD_LENGTH> password{};
    };

    struct PersistedConfigurationBlob
    {
        PersistedConfigurationPayload payload{};
        std::uint32_t crc32{0U};
    };

    static_assert(std::is_trivially_copyable_v<PersistedConfigurationPayload>);
    static_assert(std::is_trivially_copyable_v<PersistedConfigurationBlob>);
    static_assert(std::is_trivially_destructible_v<PersistedConfigurationBlob>);

    [[nodiscard]] constexpr std::uint32_t computeCrc32(std::span<std::byte const> bytes) noexcept
    {
        std::uint32_t crc = 0xFFFFFFFFU;
        for (const auto byte : bytes)
        {
            crc ^= std::to_integer<std::uint32_t>(byte);
            for (std::uint8_t bit = 0U; bit < 8U; ++bit)
            {
                const auto lsb = crc & 1U;
                crc >>= 1U;
                if (lsb != 0U)
                {
                    crc ^= 0xEDB88320U;
                }
            }
        }
        return ~crc;
    }

    namespace detail
    {
        [[nodiscard]] constexpr std::uint32_t computeCrc32String(std::string_view text) noexcept
        {
            std::uint32_t crc = 0xFFFFFFFFU;
            for (const char ch : text)
            {
                crc ^= static_cast<std::uint32_t>(static_cast<unsigned char>(ch));
                for (std::uint8_t bit = 0U; bit < 8U; ++bit)
                {
                    const auto lsb = crc & 1U;
                    crc >>= 1U;
                    if (lsb != 0U)
                    {
                        crc ^= 0xEDB88320U;
                    }
                }
            }
            return ~crc;
        }

        // Standard IEEE 802.3 CRC-32 check value for ASCII "123456789".
        static_assert(
            computeCrc32String("123456789") == 0xCBF43926U,
            "IEEE 802.3 CRC-32 compile-time self-test failed");
    } // namespace detail

    [[nodiscard]] constexpr std::uint32_t computePayloadCrc32(
        PersistedConfigurationPayload const &payload) noexcept
    {
        const auto bytes = std::bit_cast<std::array<std::byte, sizeof(PersistedConfigurationPayload)>>(payload);
        return computeCrc32(bytes);
    }

    [[nodiscard]] constexpr std::expected<PersistedConfigurationBlob, interface::ConfigWriterError>
    encode(Configuration const &configuration) noexcept
    {
        if (!isValid(configuration))
        {
            return std::unexpected(interface::ConfigWriterError::INVALID_ARGUMENT);
        }

        PersistedConfigurationBlob blob{};
        blob.payload.magic = CONFIGURATION_MAGIC;
        blob.payload.schemaVersion = CONFIGURATION_SCHEMA_VERSION;
        blob.payload.language = std::to_underlying(configuration.language);
        blob.payload.screensaverScreen = std::to_underlying(configuration.screensaverScreen);
        blob.payload.homeScreen = std::to_underlying(configuration.homeScreen);
        blob.payload.ssidLength = static_cast<std::uint8_t>(configuration.wifi.ssid.size());
        blob.payload.passwordLength = static_cast<std::uint8_t>(configuration.wifi.password.size());
        blob.payload.reserved = 0U;

        const auto ssidView = configuration.wifi.ssid.view();
        const auto passwordView = configuration.wifi.password.view();
        std::copy(ssidView.begin(), ssidView.end(), blob.payload.ssid.begin());
        std::copy(passwordView.begin(), passwordView.end(), blob.payload.password.begin());

        blob.crc32 = computePayloadCrc32(blob.payload);
        return blob;
    }

    [[nodiscard]] constexpr std::expected<Configuration, interface::ConfigReaderError>
    decode(PersistedConfigurationBlob const &blob) noexcept
    {
        using Error = interface::ConfigReaderError;

        if (blob.crc32 != computePayloadCrc32(blob.payload))
        {
            return std::unexpected(Error::INVALID_FORMAT);
        }

        const auto &payload = blob.payload;
        if (payload.magic != CONFIGURATION_MAGIC ||
            payload.schemaVersion != CONFIGURATION_SCHEMA_VERSION ||
            payload.ssidLength > MAX_WIFI_SSID_LENGTH ||
            payload.passwordLength > MAX_WIFI_PASSWORD_LENGTH)
        {
            return std::unexpected(Error::INVALID_FORMAT);
        }

        Configuration configuration{};
        configuration.language = static_cast<Language>(payload.language);
        configuration.screensaverScreen = static_cast<ScreensaverScreen>(payload.screensaverScreen);
        configuration.homeScreen = static_cast<HomeScreen>(payload.homeScreen);

        if (!isValid(configuration) ||
            !configuration.wifi.ssid.assign(
                std::string_view{payload.ssid.data(), payload.ssidLength}) ||
            !configuration.wifi.password.assign(
                std::string_view{payload.password.data(), payload.passwordLength}))
        {
            return std::unexpected(Error::INVALID_FORMAT);
        }

        return configuration;
    }

    [[nodiscard]] constexpr std::expected<Configuration, interface::ConfigReaderError>
    decode(std::span<std::byte const> rawBytes) noexcept
    {
        if (rawBytes.size() != sizeof(PersistedConfigurationBlob))
        {
            return std::unexpected(interface::ConfigReaderError::INVALID_FORMAT);
        }

        std::array<std::byte, sizeof(PersistedConfigurationBlob)> alignedBytes{};
        std::copy(rawBytes.begin(), rawBytes.end(), alignedBytes.begin());
        const auto blob = std::bit_cast<PersistedConfigurationBlob>(alignedBytes);
        return decode(blob);
    }
} // namespace configuration::codec
