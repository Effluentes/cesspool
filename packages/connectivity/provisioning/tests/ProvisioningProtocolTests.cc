#include <catch2/catch_test_macros.hpp>

#include <connectivity/provisioning/ProvisioningProtocol.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace
{
    namespace provisioning = connectivity::provisioning;

    using provisioning::ProvisionCommand;
    using provisioning::ProvisioningError;
    using provisioning::ProvisioningPhase;

    constexpr std::string_view SSID = "house-wifi";
    constexpr std::string_view PASSWORD = "correct-horse";

    std::vector<std::byte> encode(
        std::string_view ssid, std::string_view password, std::string_view serverUrl = {})
    {
        ProvisionCommand command{};
        command.requestId = 7U;
        REQUIRE(command.credentials.ssid.assign(ssid));
        REQUIRE(command.credentials.password.assign(password));
        REQUIRE(command.serverUrl.assign(serverUrl));

        std::vector<std::byte> frame(provisioning::MAX_COMMAND_SIZE);
        const auto size = provisioning::encodeCommand(command, frame);
        REQUIRE(size > 0U);
        frame.resize(size);
        return frame;
    }

    std::expected<ProvisionCommand, ProvisioningError> roundTrip(
        std::string_view ssid, std::string_view password, std::string_view serverUrl = {})
    {
        return provisioning::decodeCommand(encode(ssid, password, serverUrl));
    }

    void requireError(std::span<std::byte const> frame, ProvisioningError error)
    {
        const auto decoded = provisioning::decodeCommand(frame);
        REQUIRE_FALSE(decoded.has_value());
        REQUIRE(decoded.error() == error);
    }
} // namespace

TEST_CASE("Provisioning command carries network and server", "[provisioning][codec][unit]")
{
    const auto withoutServer = roundTrip(SSID, PASSWORD);
    REQUIRE(withoutServer.has_value());
    REQUIRE(withoutServer->requestId == 7U);
    REQUIRE(withoutServer->credentials.ssid.view() == SSID);
    REQUIRE(withoutServer->credentials.password.view() == PASSWORD);
    REQUIRE(withoutServer->serverUrl.empty());

    const auto withServer = roundTrip(SSID, PASSWORD, "https://my.server:8443/cesspool");
    REQUIRE(withServer.has_value());
    REQUIRE(withServer->credentials.password.view() == PASSWORD);
    REQUIRE(withServer->serverUrl.view() == "https://my.server:8443/cesspool");
}

TEST_CASE("Provisioning command has a fixed wire layout", "[provisioning][codec][unit]")
{
    // The phone application depends on these exact bytes.
    const std::vector<std::byte> expected{
        std::byte{2U},   // protocol version
        std::byte{1U},   // opcode: provision
        std::byte{7U},   // request ID
        std::byte{2U},   // network name length
        std::byte{0U},   // password length
        std::byte{11U},  // server address length
        std::byte{'a'}, std::byte{'b'},
        std::byte{'h'}, std::byte{'t'}, std::byte{'t'}, std::byte{'p'}, std::byte{'s'}, std::byte{':'},
        std::byte{'/'}, std::byte{'/'}, std::byte{'x'}, std::byte{'.'}, std::byte{'y'}};
    REQUIRE(encode("ab", "", "https://x.y") == expected);
}

TEST_CASE("Provisioning command of maximum size fits the frame", "[provisioning][codec][unit]")
{
    std::string url{"https://"};
    url.resize(configuration::settings::MAX_SERVER_URL_LENGTH, 'a');
    const std::string ssid(configuration::settings::MAX_WIFI_SSID_LENGTH, 's');
    const std::string key(configuration::settings::MAX_WIFI_PASSWORD_LENGTH, 'f');

    REQUIRE(encode(ssid, key, url).size() == provisioning::MAX_COMMAND_SIZE);
    const auto decoded = roundTrip(ssid, key, url);
    REQUIRE(decoded.has_value());
    REQUIRE(decoded->credentials.ssid.view() == ssid);
    REQUIRE(decoded->credentials.password.view() == key);
    REQUIRE(decoded->serverUrl.view() == url);
}

TEST_CASE("Provisioning command encoder never writes past the buffer", "[provisioning][codec][unit]")
{
    ProvisionCommand command{};
    REQUIRE(command.credentials.ssid.assign(SSID));
    std::array<std::byte, provisioning::COMMAND_HEADER_SIZE + SSID.size()> exact{};
    REQUIRE(provisioning::encodeCommand(command, exact) == exact.size());

    std::array<std::byte, exact.size() - 1U> small{};
    REQUIRE(provisioning::encodeCommand(command, small) == 0U);
    REQUIRE(std::ranges::all_of(small, [](std::byte value) { return value == std::byte{0U}; }));
}

TEST_CASE("Provisioning command with a damaged frame is malformed", "[provisioning][codec][security][unit]")
{
    auto frame = encode(SSID, PASSWORD, "https://my.server");

    SECTION("truncated at any point")
    {
        for (std::size_t size = 0U; size < frame.size(); ++size)
        {
            CAPTURE(size);
            requireError(std::span{frame}.first(size), ProvisioningError::malformedCommand);
        }
    }
    SECTION("extra byte")
    {
        frame.push_back(std::byte{0U});
        requireError(frame, ProvisioningError::malformedCommand);
    }
    SECTION("longer than any command")
    {
        frame.resize(provisioning::MAX_COMMAND_SIZE + 1U);
        requireError(frame, ProvisioningError::malformedCommand);
    }
    SECTION("length fields pointing outside the frame")
    {
        for (const std::size_t field : {3U, 4U, 5U})
        {
            CAPTURE(field);
            auto damaged = frame;
            damaged[field] = std::byte{0xFFU};
            requireError(damaged, ProvisioningError::malformedCommand);
        }
    }
    SECTION("unknown opcode")
    {
        frame[1U] = std::byte{0x7FU};
        requireError(frame, ProvisioningError::malformedCommand);
    }
}

TEST_CASE("Provisioning command of another protocol version is refused", "[provisioning][codec][unit]")
{
    auto frame = encode(SSID, PASSWORD);
    for (const std::uint8_t version : {0U, 1U, 3U})
    {
        CAPTURE(version);
        frame[0U] = std::byte{version};
        requireError(frame, ProvisioningError::unsupportedVersion);
    }
}

TEST_CASE("Provisioning command validates the network name", "[provisioning][codec][unit]")
{
    REQUIRE(roundTrip("", PASSWORD).error() == ProvisioningError::invalidSsid);
    REQUIRE(roundTrip("a", PASSWORD).has_value());

    // One character more than a network name may have; the frame itself is consistent.
    std::vector<std::byte> frame(
        provisioning::COMMAND_HEADER_SIZE + configuration::settings::MAX_WIFI_SSID_LENGTH + 1U, std::byte{'a'});
    frame[0U] = std::byte{provisioning::PROTOCOL_VERSION};
    frame[1U] = std::byte{1U};
    frame[2U] = std::byte{0U};
    frame[3U] = static_cast<std::byte>(configuration::settings::MAX_WIFI_SSID_LENGTH + 1U);
    frame[4U] = std::byte{0U};
    frame[5U] = std::byte{0U};
    requireError(frame, ProvisioningError::invalidSsid);
}

TEST_CASE("Provisioning command validates the password", "[provisioning][codec][unit]")
{
    for (const auto &accepted :
         {std::string{},
          std::string(8U, ' '),
          std::string(63U, '~'),
          std::string(64U, 'a'),
          std::string(64U, 'F'),
          std::string(64U, '9')})
    {
        CAPTURE(accepted);
        REQUIRE(roundTrip(SSID, accepted).has_value());
    }

    for (const auto &rejected :
         {std::string(1U, 'a'),
          std::string(7U, 'a'),
          std::string{"tab\tinside"},
          std::string{"delete\x7F!"},
          std::string{"za\xC5\xBC\xC3\xB3\xC5\x82\xC4\x87"},
          std::string(64U, 'g')})
    {
        CAPTURE(rejected);
        REQUIRE(roundTrip(SSID, rejected).error() == ProvisioningError::invalidPassword);
    }
}

TEST_CASE("Provisioning command validates the server address", "[provisioning][codec][unit]")
{
    for (const std::string_view rejected :
         {"http://my.server",
          "my.server",
          "https://",
          "https://:8443",
          "https://user@my.server",
          "https://my.server/?a=b",
          "https://my server"})
    {
        CAPTURE(rejected);
        REQUIRE(roundTrip(SSID, PASSWORD, rejected).error() == ProvisioningError::invalidServerUrl);
    }
}

TEST_CASE("Provisioning status has a fixed wire layout", "[provisioning][codec][unit]")
{
    constexpr auto ENCODED = provisioning::encodeStatus(
        {.phase = ProvisioningPhase::connecting,
         .error = ProvisioningError::busy,
         .requestId = 0x12U,
         .attempt = 0x34U});
    STATIC_REQUIRE(
        ENCODED == provisioning::EncodedStatus{
                       std::byte{2U}, std::byte{3U}, std::byte{9U}, std::byte{0x12U}, std::byte{0x34U}});
}

TEST_CASE("Bluetooth attributes differ only in their identifier", "[provisioning][unit]")
{
    // 7d2f0001-5c1b-4e6a-9b0e-3a64c1f0b7e5, least significant byte first.
    STATIC_REQUIRE(
        provisioning::SERVICE_UUID ==
        provisioning::Uuid128{
            0xE5U, 0xB7U, 0xF0U, 0xC1U, 0x64U, 0x3AU, 0x0EU, 0x9BU,
            0x6AU, 0x4EU, 0x1BU, 0x5CU, 0x01U, 0x00U, 0x2FU, 0x7DU});

    auto expected = provisioning::SERVICE_UUID;
    expected[12U] = 0x02U;
    REQUIRE(provisioning::COMMAND_UUID == expected);
    expected[12U] = 0x03U;
    REQUIRE(provisioning::STATUS_UUID == expected);
}
