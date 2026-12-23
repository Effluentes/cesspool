#include <catch2/catch_test_macros.hpp>

#include <cloud/configuration_sync/Authorization.hh>
#include <cloud/configuration_sync/BinaryPayloadCodec.hh>
#include <cloud/configuration_sync/Endpoint.hh>
#include <cloud/configuration_sync/PayloadCodecDecorator.hh>
#include <connectivity/provisioning/ProvisioningProtocol.hh>
#include <runtime/actors/common/ExponentialBackoff.hh>
#include <sandbox/World.hh>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>

// catch_discover_tests runs every TEST_CASE in its own process, as World requires.
namespace
{
    using namespace std::chrono_literals;
    using connectivity::provisioning::ProvisioningError;
    using connectivity::provisioning::ProvisioningPhase;
    using sandbox::World;
    using Screen = sandbox::VirtualDisplay::Screen;

    constexpr std::string_view SSID = "house-wifi";
    constexpr std::string_view PASSWORD = "correct-horse";

    bool reachesPhase(World &world, ProvisioningPhase phase, std::chrono::milliseconds limit)
    {
        return world.runUntil([&world, phase] { return world.phone.lastStatus().phase == phase; }, limit);
    }

    bool reachesScreen(World &world, Screen screen, std::chrono::milliseconds limit)
    {
        return world.runUntil([&world, screen] { return world.display.screen == screen; }, limit);
    }

    configuration::Configuration provisionedConfiguration()
    {
        configuration::Configuration value{};
        REQUIRE(value.wifi.ssid.assign(SSID));
        REQUIRE(value.wifi.password.assign(PASSWORD));
        value.deviceCredential.bytes.fill(0xA5U);
        return value;
    }
} // namespace

TEST_CASE("First configuration completes from pairing to server settings", "[sandbox][happy_path]")
{
    World world{};

    REQUIRE(world.pairPhone());
    REQUIRE(world.phone.submit(SSID, PASSWORD));
    REQUIRE(reachesPhase(world, ProvisioningPhase::completed, 10s));
    REQUIRE(world.storage.stored.has_value());
    REQUIRE(world.storage.stored->wifi.ssid.view() == SSID);
    REQUIRE(world.storage.stored->wifi.password.view() == PASSWORD);

    REQUIRE(reachesScreen(world, Screen::DEVICE_CLAIM, 30s));
    REQUIRE_FALSE(world.phone.advertising());
    REQUIRE(world.backend.lastDeviceId == World::DEVICE_ID);
    REQUIRE(world.display.secondLine == sandbox::VirtualBackend::CLAIM_CODE);

    REQUIRE(world.backend.claim(world.display.secondLine));
    world.backend.configure(
        {.language = configuration::Language::polish,
         .screensaverScreen = configuration::ScreensaverScreen::sensors,
         .homeScreen = configuration::HomeScreen::main_menu});
    REQUIRE(reachesScreen(world, Screen::MAIN_MENU, 30s));
    world.run(1s);
    REQUIRE(world.storage.stored->language == configuration::Language::polish);
    REQUIRE(world.storage.stored->wifi.ssid.view() == SSID);

    // The applied revision is reported back, so nothing is written again.
    const auto writes = world.storage.writeCount;
    world.run(2min);
    REQUIRE(world.backend.lastKnownRevision == world.backend.revision);
    REQUIRE(world.storage.writeCount == writes);
    REQUIRE(world.restart.count == 0U);
}

TEST_CASE("Server address from the phone is stored and used", "[sandbox][server]")
{
    World world{};
    REQUIRE(world.pairPhone());
    REQUIRE(world.phone.submit(SSID, PASSWORD, "https://my.server"));
    REQUIRE(reachesScreen(world, Screen::DEVICE_CLAIM, 30s));

    REQUIRE(world.storage.stored->serverUrl.view() == "https://my.server");
    REQUIRE(world.backend.lastUrl == "https://my.server/api/v1/device/configuration");

    // Settings received later must not erase the address.
    REQUIRE(world.backend.claim(world.display.secondLine));
    world.backend.configure({.language = configuration::Language::polish});
    REQUIRE(world.runUntil(
        [&world] { return world.storage.stored->language == configuration::Language::polish; }, 30s));
    REQUIRE(world.storage.stored->serverUrl.view() == "https://my.server");
}

TEST_CASE("Empty server field selects the firmware default", "[sandbox][server]")
{
    World world{};
    REQUIRE(world.pairPhone());
    REQUIRE(world.phone.submit(SSID, PASSWORD));
    REQUIRE(reachesScreen(world, Screen::DEVICE_CLAIM, 30s));
    REQUIRE(world.storage.stored->serverUrl.empty());
    REQUIRE(world.backend.lastUrl == "https://default.example/api/v1/device/configuration");
}

TEST_CASE("Device without any server address works locally and sends nothing", "[sandbox][server]")
{
    World world{provisionedConfiguration(), {}, ""};
    world.run(5min);
    REQUIRE(world.wifi.connected());
    REQUIRE(world.backend.requestCount == 0U);
    REQUIRE(world.display.screen == Screen::TANK_LEVEL);
}

TEST_CASE("Knowing the device ID gives an impostor nothing", "[sandbox][zero_trust]")
{
    World world{};
    REQUIRE(world.pairPhone());
    REQUIRE(world.phone.submit(SSID, PASSWORD));
    REQUIRE(reachesScreen(world, Screen::DEVICE_CLAIM, 30s));

    cloud::ConfigurationRequest forged{};
    REQUIRE(forged.deviceId.assign(world.backend.lastDeviceId));
    const std::string forgedAuthorization = "Bearer " + std::string(64U, '0');

    // Before the claim: the impostor gets a different code than the one on the display.
    const auto pending = world.backend.answer(forgedAuthorization, forged);
    REQUIRE(pending.kind == cloud::ResponseKind::awaitingClaim);
    REQUIRE(pending.claimCode.view() != std::string_view{world.display.secondLine});

    // After the claim: still no access to the owner's configuration.
    REQUIRE(world.backend.claim(world.display.secondLine));
    REQUIRE(world.backend.answer(forgedAuthorization, forged).kind == cloud::ResponseKind::awaitingClaim);
    REQUIRE(world.backend.answer(world.backend.lastAuthorization, forged).kind ==
            cloud::ResponseKind::configured);
}

TEST_CASE("Every server receives its own device credential", "[sandbox][zero_trust]")
{
    World world{provisionedConfiguration()};
    REQUIRE(world.runUntil([&world] { return world.backend.requestCount > 0U; }, 10s));
    const auto firstAuthorization = world.backend.lastAuthorization;

    world.requestReconfiguration();
    REQUIRE(world.runUntil([&world] { return world.phone.advertising(); }, 1s));
    REQUIRE(world.phone.pair(world.phone.currentPasskey()));
    REQUIRE(reachesPhase(world, ProvisioningPhase::awaitingCredentials, 1s));
    REQUIRE(world.phone.submit(SSID, PASSWORD, "https://other.server"));

    REQUIRE(world.runUntil([&world] { return world.backend.lastUrl.starts_with("https://other.server/"); }, 30s));
    REQUIRE(world.backend.lastAuthorization != firstAuthorization);
}

TEST_CASE("Changing only Wi-Fi keeps the device credential", "[sandbox][zero_trust]")
{
    World world{provisionedConfiguration()};
    REQUIRE(world.runUntil([&world] { return world.wifi.connected(); }, 5s));

    world.requestReconfiguration();
    REQUIRE(world.runUntil([&world] { return world.phone.advertising(); }, 1s));
    REQUIRE(world.phone.pair(world.phone.currentPasskey()));
    REQUIRE(reachesPhase(world, ProvisioningPhase::awaitingCredentials, 1s));
    REQUIRE(world.phone.submit(SSID, PASSWORD));
    REQUIRE(reachesPhase(world, ProvisioningPhase::completed, 10s));
    REQUIRE(world.storage.stored->deviceCredential == provisionedConfiguration().deviceCredential);
}

TEST_CASE("Configuration without a credential gets one before contacting the server", "[sandbox][zero_trust]")
{
    auto migrated = provisionedConfiguration();
    migrated.deviceCredential = {};
    World world{migrated};
    REQUIRE(world.runUntil([&world] { return world.backend.requestCount > 0U; }, 10s));
    REQUIRE_FALSE(world.storage.stored->deviceCredential.empty());
    REQUIRE(world.backend.lastAuthorization ==
            cloud::makeAuthorization(world.storage.stored->deviceCredential).view());
}

TEST_CASE("Unsaved credential keeps the device off the server", "[sandbox][zero_trust][fault]")
{
    auto migrated = provisionedConfiguration();
    migrated.deviceCredential = {};
    World world{migrated};
    world.storage.failWrites = true;
    world.run(1min);
    REQUIRE(world.wifi.connected());
    REQUIRE(world.backend.requestCount == 0U);
    REQUIRE(world.restart.count == 0U);
}

TEST_CASE("Invalid server address is rejected before Wi-Fi is touched", "[sandbox][server]")
{
    World world{};
    REQUIRE(world.pairPhone());
    REQUIRE(world.phone.submit(SSID, PASSWORD, "http://my.server"));
    world.run(10ms);
    REQUIRE(world.phone.lastStatus().error == ProvisioningError::invalidServerUrl);
    REQUIRE(world.wifi.connectCount == 0U);
    REQUIRE_FALSE(world.storage.stored.has_value());
}

TEST_CASE("Wrong Wi-Fi password is reported and can be corrected", "[sandbox][fault]")
{
    World world{};
    REQUIRE(world.pairPhone());

    REQUIRE(world.phone.submit(SSID, "wrong-password"));
    REQUIRE(reachesPhase(world, ProvisioningPhase::connecting, 1s));
    REQUIRE(reachesPhase(world, ProvisioningPhase::awaitingCredentials, 45s));
    REQUIRE(world.phone.lastStatus().error == ProvisioningError::authenticationFailed);
    REQUIRE_FALSE(world.storage.stored.has_value());

    REQUIRE(world.phone.submit(SSID, PASSWORD));
    REQUIRE(reachesPhase(world, ProvisioningPhase::completed, 10s));
    REQUIRE(world.storage.stored.has_value());
    REQUIRE(world.restart.count == 0U);
}

TEST_CASE("Unknown network is reported as not found", "[sandbox][fault]")
{
    World world{};
    REQUIRE(world.pairPhone());
    REQUIRE(world.phone.submit("other-network", PASSWORD));
    REQUIRE(reachesPhase(world, ProvisioningPhase::connecting, 1s));
    REQUIRE(reachesPhase(world, ProvisioningPhase::awaitingCredentials, 45s));
    REQUIRE(world.phone.lastStatus().error == ProvisioningError::accessPointNotFound);
}

TEST_CASE("Failed pairing rotates the passkey", "[sandbox][security]")
{
    World world{};
    REQUIRE(world.runUntil([&world] { return world.display.secondLine.size() == 6U; }, 5s));
    const auto firstPasskey = world.display.secondLine;
    const std::string wrongPasskey = firstPasskey == "000000" ? "111111" : "000000";

    REQUIRE_FALSE(world.phone.pair(wrongPasskey));
    world.run(10ms);

    REQUIRE(world.display.secondLine.size() == 6U);
    REQUIRE(world.display.secondLine != firstPasskey);
    REQUIRE_FALSE(world.phone.pair(firstPasskey));
    world.run(10ms);
    REQUIRE(world.pairPhone());
}

TEST_CASE("Unused passkey expires after the pairing window", "[sandbox][security]")
{
    World world{};
    REQUIRE(world.runUntil([&world] { return world.display.secondLine.size() == 6U; }, 5s));
    const auto firstPasskey = world.display.secondLine;

    world.run(5min + 1s);

    REQUIRE(world.phone.advertising());
    REQUIRE(world.display.secondLine != firstPasskey);
}

TEST_CASE("Bluetooth loss during verification does not abort provisioning", "[sandbox][fault]")
{
    World world{};
    REQUIRE(world.pairPhone());
    REQUIRE(world.phone.submit(SSID, PASSWORD));
    world.run(500ms);
    world.phone.drop();

    REQUIRE(world.runUntil([&world] { return world.storage.stored.has_value(); }, 10s));
    REQUIRE(reachesScreen(world, Screen::DEVICE_CLAIM, 30s));
}

TEST_CASE("Storage failure is reported without rebooting the device", "[sandbox][fault]")
{
    World world{};
    world.storage.failWrites = true;
    REQUIRE(world.pairPhone());
    REQUIRE(world.phone.submit(SSID, PASSWORD));
    // Saving fails within one scheduler step, so only the resulting status is observable.
    REQUIRE(world.runUntil(
        [&world] { return world.phone.lastStatus().error == ProvisioningError::storageFailure; }, 10s));
    REQUIRE(world.phone.lastStatus().phase == ProvisioningPhase::awaitingCredentials);

    world.storage.failWrites = false;
    REQUIRE(world.phone.submit(SSID, PASSWORD));
    REQUIRE(reachesPhase(world, ProvisioningPhase::completed, 10s));
    REQUIRE(world.restart.count == 0U);
}

TEST_CASE("Unavailable Bluetooth is retried without a reboot loop", "[sandbox][fault]")
{
    World world{};
    world.phone.failStart = true;
    world.run(1min);
    REQUIRE(world.phone.startCount >= 5U);
    REQUIRE(world.restart.count == 0U);

    world.phone.failStart = false;
    REQUIRE(world.pairPhone());
}

TEST_CASE("Bluetooth stack failure during a session recovers with a new passkey", "[sandbox][fault]")
{
    World world{};
    REQUIRE(world.runUntil([&world] { return world.display.secondLine.size() == 6U; }, 5s));
    const auto firstPasskey = world.display.secondLine;

    world.phone.crashRadio();
    REQUIRE(reachesPhase(world, ProvisioningPhase::unavailable, 1s));
    REQUIRE(reachesPhase(world, ProvisioningPhase::advertising, 15s));
    REQUIRE(world.display.secondLine != firstPasskey);
    REQUIRE(world.pairPhone());
    REQUIRE(world.restart.count == 0U);
}

TEST_CASE("Bluetooth stack failure during a rejected attempt restarts the transport", "[sandbox][fault]")
{
    World world{};
    REQUIRE(world.pairPhone());
    REQUIRE(world.phone.submit(SSID, "wrong-password"));
    REQUIRE(reachesPhase(world, ProvisioningPhase::connecting, 1s));
    world.phone.crashRadio();

    REQUIRE(reachesPhase(world, ProvisioningPhase::unavailable, 45s));
    REQUIRE(world.pairPhone());
    REQUIRE(world.phone.submit(SSID, PASSWORD));
    REQUIRE(reachesPhase(world, ProvisioningPhase::completed, 10s));
}

TEST_CASE("Malformed commands and write floods cannot crash the device", "[sandbox][security]")
{
    World world{};
    REQUIRE(world.pairPhone());

    const std::array<std::byte, 3U> garbage{std::byte{0xFFU}, std::byte{0x00U}, std::byte{0x01U}};
    for (std::size_t index = 0U; index < 200U; ++index)
    {
        REQUIRE(world.phone.write(garbage));
    }
    world.run(10ms);
    REQUIRE(world.phone.lastStatus().phase == ProvisioningPhase::awaitingCredentials);
    REQUIRE(world.phone.lastStatus().error == ProvisioningError::malformedCommand);

    REQUIRE(world.phone.submit(SSID, PASSWORD));
    REQUIRE(reachesPhase(world, ProvisioningPhase::completed, 10s));
}

TEST_CASE("Server outage keeps Wi-Fi and recovers automatically", "[sandbox][fault][cloud]")
{
    World world{provisionedConfiguration()};
    world.backend.online = false;
    world.run(3min);
    REQUIRE(world.wifi.connected());
    REQUIRE(world.wifi.connectCount == 1U);
    REQUIRE(world.backend.requestCount < 20U);

    world.backend.online = true;
    REQUIRE(reachesScreen(world, Screen::DEVICE_CLAIM, 6min));
    REQUIRE(world.restart.count == 0U);
}

TEST_CASE("Corrupted server response is never applied", "[sandbox][fault][cloud]")
{
    World world{provisionedConfiguration()};
    world.backend.claimed = true;
    world.backend.corruptResponses = true;
    world.backend.configure({.language = configuration::Language::polish});
    world.run(1min);
    REQUIRE(world.storage.writeCount == 0U);

    world.backend.corruptResponses = false;
    REQUIRE(world.runUntil([&world] { return world.storage.writeCount == 1U; }, 6min));
    REQUIRE(world.storage.stored->language == configuration::Language::polish);
}

TEST_CASE("Configured device skips Bluetooth and reconnects after link loss", "[sandbox][wifi]")
{
    World world{provisionedConfiguration()};
    REQUIRE(world.runUntil([&world] { return world.wifi.connected(); }, 5s));
    REQUIRE(world.phone.startCount == 0U);

    world.wifi.accessPointOnline = false;
    world.wifi.loseLink();
    world.run(1min);
    REQUIRE_FALSE(world.wifi.connected());

    world.wifi.accessPointOnline = true;
    REQUIRE(world.runUntil([&world] { return world.wifi.connected(); }, 2min));
}

TEST_CASE("Expired reconfiguration restores the stored network", "[sandbox][wifi]")
{
    World world{provisionedConfiguration()};
    REQUIRE(world.runUntil([&world] { return world.wifi.connected(); }, 5s));

    world.requestReconfiguration();
    REQUIRE(world.runUntil([&world] { return world.phone.advertising(); }, 1s));
    world.run(5min + 1s);

    REQUIRE_FALSE(world.phone.advertising());
    REQUIRE(world.wifi.connected());
    REQUIRE(world.storage.stored->wifi.ssid.view() == SSID);
}

TEST_CASE("Dismissed claim screen does not come back for the same code", "[sandbox][cloud]")
{
    World world{provisionedConfiguration()};
    REQUIRE(reachesScreen(world, Screen::DEVICE_CLAIM, 30s));
    world.display.inputs.push_back(sandbox::VirtualDisplay::Input::BACK);
    REQUIRE(reachesScreen(world, Screen::TANK_LEVEL, 1s));
    world.run(30s);
    REQUIRE(world.display.screen == Screen::TANK_LEVEL);
}

TEST_CASE("Provisioning command validates credentials", "[provisioning][codec][unit]")
{
    namespace provisioning = connectivity::provisioning;

    const auto roundTrip =
        [](std::string_view ssid, std::string_view password, std::string_view serverUrl = {})
    {
        provisioning::ProvisionCommand command{};
        command.requestId = 7U;
        REQUIRE(command.serverUrl.assign(serverUrl));
        REQUIRE(command.credentials.ssid.assign(ssid));
        REQUIRE(command.credentials.password.assign(password));
        std::array<std::byte, provisioning::MAX_COMMAND_SIZE> frame{};
        const auto size = provisioning::encodeCommand(command, frame);
        return provisioning::decodeCommand(std::span{frame}.first(size));
    };

    const auto valid = roundTrip(SSID, PASSWORD);
    REQUIRE(valid.has_value());
    REQUIRE(valid->requestId == 7U);
    REQUIRE(valid->credentials.ssid.view() == SSID);
    REQUIRE(valid->credentials.password.view() == PASSWORD);

    REQUIRE(valid->serverUrl.empty());

    const auto withServer = roundTrip(SSID, PASSWORD, "https://my.server:8443/cesspool");
    REQUIRE(withServer.has_value());
    REQUIRE(withServer->credentials.password.view() == PASSWORD);
    REQUIRE(withServer->serverUrl.view() == "https://my.server:8443/cesspool");
    for (const auto *const rejected :
         {"http://my.server", "my.server", "https://", "https://:8443", "https://user@my.server",
          "https://my.server/?a=b", "https://my server"})
    {
        REQUIRE(roundTrip(SSID, PASSWORD, rejected).error() == ProvisioningError::invalidServerUrl);
    }

    REQUIRE(roundTrip(SSID, "").has_value());
    REQUIRE(roundTrip(SSID, std::string(64U, 'a')).has_value());
    REQUIRE(roundTrip("", PASSWORD).error() == ProvisioningError::invalidSsid);
    REQUIRE(roundTrip(SSID, "short").error() == ProvisioningError::invalidPassword);
    REQUIRE(roundTrip(SSID, std::string(64U, 'z')).error() == ProvisioningError::invalidPassword);
}

TEST_CASE("Endpoint is built from the base address", "[cloud][unit]")
{
    REQUIRE(cloud::makeConfigurationEndpoint("https://my.server").view() ==
            "https://my.server/api/v1/device/configuration");
    REQUIRE(cloud::makeConfigurationEndpoint("https://my.server:8443/cesspool/").view() ==
            "https://my.server:8443/cesspool/api/v1/device/configuration");
    REQUIRE(cloud::makeConfigurationEndpoint("http://my.server").empty());
    REQUIRE(cloud::makeConfigurationEndpoint("").empty());
}

TEST_CASE("Binary server payload rejects every single-byte corruption", "[cloud][codec][unit]")
{
    const cloud::BinaryPayloadCodec codec{};
    cloud::ConfigurationResponse response{};
    response.kind = cloud::ResponseKind::configured;
    response.revision = 0x12345678U;
    response.pollSeconds = 900U;
    response.settings.language = configuration::Language::polish;

    std::array<std::byte, cloud::BinaryPayloadCodec::MAX_RESPONSE_SIZE> buffer{};
    const auto size = cloud::BinaryPayloadCodec::encodeResponse(response, buffer);
    REQUIRE(size.has_value());
    const auto frame = std::span{buffer}.first(*size);

    const auto decoded = codec.decodeResponse(cloud::BinaryPayloadCodec::CONTENT_TYPE, frame);
    REQUIRE(decoded.has_value());
    REQUIRE(decoded->revision == response.revision);
    REQUIRE(decoded->pollSeconds == response.pollSeconds);
    REQUIRE(decoded->settings == response.settings);

    for (auto &value : frame)
    {
        value ^= std::byte{0x01U};
        REQUIRE_FALSE(codec.decodeResponse(cloud::BinaryPayloadCodec::CONTENT_TYPE, frame).has_value());
        value ^= std::byte{0x01U};
    }
    for (std::size_t length = 0U; length < frame.size(); ++length)
    {
        REQUIRE_FALSE(
            codec.decodeResponse(cloud::BinaryPayloadCodec::CONTENT_TYPE, frame.first(length)).has_value());
    }
}

TEST_CASE("Additional response format is added as a decorator", "[cloud][codec][unit]")
{
    // Minimal text format standing in for JSON or CBOR: the body is just "pl" or "en".
    class TextFormat final : public cloud::ResponseFormatDecorator
    {
    public:
        using cloud::ResponseFormatDecorator::ResponseFormatDecorator;

    private:
        [[nodiscard]] std::string_view formatContentType() const noexcept override
        {
            return "text/plain";
        }

        [[nodiscard]] std::expected<cloud::ConfigurationResponse, cloud::interface::CodecError> decodeFormat(
            std::span<std::byte const> body) const noexcept override
        {
            if (body.size() != 2U)
            {
                return std::unexpected(cloud::interface::CodecError::MALFORMED);
            }
            cloud::ConfigurationResponse response{};
            response.kind = cloud::ResponseKind::configured;
            response.settings.language = body[0U] == std::byte{'p'} ? configuration::Language::polish
                                                                   : configuration::Language::english;
            return response;
        }
    };

    const cloud::BinaryPayloadCodec binary{};
    const TextFormat codec{binary};

    std::array<std::string_view, 4U> formats{};
    REQUIRE(codec.acceptedContentTypes(formats) == 2U);
    REQUIRE(formats[0U] == "text/plain");
    REQUIRE(formats[1U] == cloud::BinaryPayloadCodec::CONTENT_TYPE);
    REQUIRE(codec.requestContentType() == cloud::BinaryPayloadCodec::CONTENT_TYPE);

    const std::array<std::byte, 2U> text{std::byte{'p'}, std::byte{'l'}};
    const auto fromText = codec.decodeResponse("text/plain", text);
    REQUIRE(fromText.has_value());
    REQUIRE(fromText->settings.language == configuration::Language::polish);

    std::array<std::byte, cloud::BinaryPayloadCodec::MAX_RESPONSE_SIZE> buffer{};
    const auto size = cloud::BinaryPayloadCodec::encodeResponse({}, buffer);
    REQUIRE(size.has_value());
    REQUIRE(codec
                .decodeResponse(cloud::BinaryPayloadCodec::CONTENT_TYPE, std::span{buffer}.first(*size))
                .has_value());
    REQUIRE(codec.decodeResponse("application/unknown", text).error() ==
            cloud::interface::CodecError::UNSUPPORTED_FORMAT);
}

TEST_CASE("Backoff grows to its limit and stays inside the jitter range", "[runtime][unit]")
{
    runtime::actors::ExponentialBackoff policy{1s, 60s};
    REQUIRE(policy.next(0U) == 500ms);
    REQUIRE(policy.next(0U) == 1s);
    REQUIRE(policy.next(0U) == 2s);
    for (std::size_t index = 0U; index < 40U; ++index)
    {
        const auto delay = policy.next(0xFFFFFFFFU);
        REQUIRE(delay >= 2s);
        REQUIRE(delay <= 60s);
    }
    policy.reset();
    REQUIRE(policy.next(0U) == 500ms);
}
