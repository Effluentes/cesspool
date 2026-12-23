#include <catch2/catch_test_macros.hpp>

#include <configuration/settings/ConfigurationCodec.hh>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace
{
    namespace codec = configuration::settings::codec;

    using configuration::settings::Configuration;
    using configuration::settings::HomeScreen;
    using configuration::settings::Language;
    using configuration::settings::ScreensaverScreen;
    using configuration::settings::interface::ConfigReaderError;
    using configuration::settings::interface::ConfigWriterError;

    using BlobBytes = std::array<std::byte, sizeof(codec::PersistedConfigurationBlob)>;
    using LegacyBytes = std::array<std::byte, codec::LEGACY_BLOB_SIZE_5>;

    Configuration sampleConfiguration()
    {
        Configuration value{};
        value.preferences.language = Language::polish;
        value.preferences.screensaverScreen = ScreensaverScreen::tankLevel;
        value.preferences.homeScreen = HomeScreen::sensors;
        REQUIRE(value.wifi.ssid.assign("house-wifi"));
        REQUIRE(value.wifi.password.assign("correct-horse"));
        REQUIRE(value.serverUrl.assign("https://my.server"));
        value.deviceCredential.bytes.fill(0xA5U);
        return value;
    }

    codec::PersistedConfigurationBlob sampleBlob()
    {
        const auto encoded = codec::encode(sampleConfiguration());
        REQUIRE(encoded.has_value());
        return *encoded;
    }

    // Recomputes the checksum, so only the field checks can reject the record.
    void reseal(codec::PersistedConfigurationBlob &blob)
    {
        blob.crc32 = codec::computePayloadCrc32(blob.payload);
    }

    // Schema 5: the same prefix, with the CRC right after the password.
    LegacyBytes legacyRecord(std::uint16_t schemaVersion)
    {
        auto blob = sampleBlob();
        blob.payload.schemaVersion = schemaVersion;
        blob.payload.serverUrlLength = 0U;
        const auto bytes = std::bit_cast<BlobBytes>(blob);

        LegacyBytes legacy{};
        std::copy_n(bytes.begin(), codec::LEGACY_PAYLOAD_SIZE_5, legacy.begin());
        const auto crc = std::bit_cast<std::array<std::byte, sizeof(std::uint32_t)>>(
            foundation::core::crc32(std::span{legacy}.first(codec::LEGACY_PAYLOAD_SIZE_5)));
        std::ranges::copy(crc, legacy.begin() + codec::LEGACY_PAYLOAD_SIZE_5);
        return legacy;
    }

    void requireInvalid(codec::PersistedConfigurationBlob const &blob)
    {
        const auto decoded = codec::decode(blob);
        REQUIRE_FALSE(decoded.has_value());
        REQUIRE(decoded.error() == ConfigReaderError::invalidFormat);
    }
} // namespace

TEST_CASE("ConfigurationCodec restores every stored field", "[configuration][codec][unit]")
{
    const auto original = sampleConfiguration();
    const auto bytes = std::bit_cast<BlobBytes>(sampleBlob());
    const auto decoded = codec::decode(bytes);

    REQUIRE(decoded.has_value());
    REQUIRE(decoded->preferences.language == original.preferences.language);
    REQUIRE(decoded->preferences.screensaverScreen == original.preferences.screensaverScreen);
    REQUIRE(decoded->preferences.homeScreen == original.preferences.homeScreen);
    REQUIRE(decoded->wifi.ssid == original.wifi.ssid);
    REQUIRE(decoded->wifi.password == original.wifi.password);
    REQUIRE(decoded->serverUrl == original.serverUrl);
    REQUIRE(decoded->deviceCredential == original.deviceCredential);
}

TEST_CASE("ConfigurationCodec stores fields of maximum length", "[configuration][codec][unit]")
{
    std::string url{"https://"};
    url.resize(configuration::settings::MAX_SERVER_URL_LENGTH, 'c');

    Configuration original{};
    REQUIRE(original.wifi.ssid.assign(std::string(configuration::settings::MAX_WIFI_SSID_LENGTH, 'a')));
    REQUIRE(original.wifi.password.assign(std::string(configuration::settings::MAX_WIFI_PASSWORD_LENGTH, 'b')));
    REQUIRE(original.serverUrl.assign(url));

    const auto encoded = codec::encode(original);
    REQUIRE(encoded.has_value());
    const auto decoded = codec::decode(*encoded);
    REQUIRE(decoded.has_value());
    REQUIRE(decoded->wifi.ssid == original.wifi.ssid);
    REQUIRE(decoded->wifi.password == original.wifi.password);
    REQUIRE(decoded->serverUrl == original.serverUrl);
}

TEST_CASE("ConfigurationCodec refuses to store an invalid configuration", "[configuration][codec][unit]")
{
    auto value = sampleConfiguration();
    SECTION("unknown option")
    {
        value.preferences.language = Language::count;
    }
    SECTION("insecure server address")
    {
        REQUIRE(value.serverUrl.assign("http://my.server"));
    }

    const auto encoded = codec::encode(value);
    REQUIRE_FALSE(encoded.has_value());
    REQUIRE(encoded.error() == ConfigWriterError::invalidArgument);
}

TEST_CASE("ConfigurationCodec detects damage in any byte", "[configuration][codec][unit]")
{
    auto bytes = std::bit_cast<BlobBytes>(sampleBlob());
    for (std::size_t index = 0U; index < bytes.size(); ++index)
    {
        CAPTURE(index);
        bytes[index] ^= std::byte{0x01U};
        REQUIRE_FALSE(codec::decode(bytes).has_value());
        bytes[index] ^= std::byte{0x01U};
    }
    REQUIRE(codec::decode(bytes).has_value());
}

TEST_CASE("ConfigurationCodec rejects records of a wrong size", "[configuration][codec][unit]")
{
    const auto bytes = std::bit_cast<BlobBytes>(sampleBlob());
    for (std::size_t size = 0U; size < bytes.size(); ++size)
    {
        CAPTURE(size);
        const auto decoded = codec::decode(std::span{bytes}.first(size));
        REQUIRE_FALSE(decoded.has_value());
        REQUIRE(decoded.error() == ConfigReaderError::invalidFormat);
    }

    std::array<std::byte, sizeof(codec::PersistedConfigurationBlob) + 1U> oversized{};
    std::ranges::copy(bytes, oversized.begin());
    REQUIRE_FALSE(codec::decode(oversized).has_value());
}

TEST_CASE("ConfigurationCodec validates fields even when the checksum matches", "[configuration][codec][unit]")
{
    auto blob = sampleBlob();
    SECTION("foreign record")
    {
        blob.payload.magic ^= 1U;
    }
    SECTION("newer schema")
    {
        blob.payload.schemaVersion = codec::CONFIGURATION_SCHEMA_VERSION + 1U;
    }
    SECTION("network name length")
    {
        blob.payload.ssidLength = configuration::settings::MAX_WIFI_SSID_LENGTH + 1U;
    }
    SECTION("password length")
    {
        blob.payload.passwordLength = configuration::settings::MAX_WIFI_PASSWORD_LENGTH + 1U;
    }
    SECTION("server address length")
    {
        blob.payload.serverUrlLength = configuration::settings::MAX_SERVER_URL_LENGTH + 1U;
    }
    SECTION("unknown option")
    {
        blob.payload.homeScreen = static_cast<std::uint8_t>(HomeScreen::count);
    }
    SECTION("insecure server address")
    {
        blob.payload.serverUrl[4U] = ':'; // "http:://my.server"
    }

    reseal(blob);
    requireInvalid(blob);
}

TEST_CASE("ConfigurationCodec migrates schema 5 records", "[configuration][codec][migration][unit]")
{
    const auto original = sampleConfiguration();
    auto legacy = legacyRecord(codec::LEGACY_SCHEMA_VERSION_5);

    const auto migrated = codec::decode(legacy);
    REQUIRE(migrated.has_value());
    REQUIRE(migrated->wifi.ssid == original.wifi.ssid);
    REQUIRE(migrated->wifi.password == original.wifi.password);
    REQUIRE(migrated->preferences.language == original.preferences.language);
    REQUIRE(migrated->preferences.screensaverScreen == original.preferences.screensaverScreen);
    REQUIRE(migrated->preferences.homeScreen == original.preferences.homeScreen);
    REQUIRE(migrated->serverUrl.empty());
    REQUIRE(migrated->deviceCredential.empty());

    legacy[20U] ^= std::byte{0x01U};
    REQUIRE_FALSE(codec::decode(legacy).has_value());
}

TEST_CASE("ConfigurationCodec migrates nothing but schema 5", "[configuration][codec][migration][unit]")
{
    REQUIRE_FALSE(codec::decode(legacyRecord(4U)).has_value());
    REQUIRE_FALSE(codec::decode(legacyRecord(codec::CONFIGURATION_SCHEMA_VERSION)).has_value());
}
