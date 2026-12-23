#include <catch2/catch_test_macros.hpp>

#include <cloud/device_api/Authorization.hh>
#include <connectivity/provisioning/ProvisioningProtocol.hh>
#include <sct/World.hh>

#include <array>
#include <chrono>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

// catch_discover_tests runs every TEST_CASE in its own process, as World requires.
namespace
{
    using namespace std::chrono_literals;
    using configuration::rnd_flags::FlagId;
    using configuration::rnd_flags::LogLevel;
    using connectivity::provisioning::ProvisioningError;
    using connectivity::provisioning::ProvisioningPhase;
    using observability::logs::Severity;
    using sct::World;
    using Screen = sct::VirtualDisplay::Screen;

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

    configuration::settings::Configuration provisionedConfiguration()
    {
        configuration::settings::Configuration value{};
        REQUIRE(value.wifi.ssid.assign(SSID));
        REQUIRE(value.wifi.password.assign(PASSWORD));
        value.deviceCredential.bytes.fill(0xA5U);
        return value;
    }

    // Asks for ten minutes of trace logs on a claimed device.
    bool enableRemoteTrace(World &world)
    {
        world.backend.claimed = true;
        return world.backend.flags.add(
                   {.id = std::to_underlying(FlagId::logLevel),
                    .value = std::to_underlying(LogLevel::trace),
                    .remainingSeconds = 600U}) &&
               world.runUntil([&world] { return world.logLevel.get() == Severity::trace; }, 30s);
    }
} // namespace

TEST_CASE("First configuration completes from pairing to server settings", "[sct][happy_path]")
{
    World world{};

    REQUIRE(world.pairPhone());
    REQUIRE(world.phone.submit(SSID, PASSWORD));
    REQUIRE(reachesPhase(world, ProvisioningPhase::completed, 10s));
    REQUIRE(world.storage.stored.has_value());
    REQUIRE(world.storage.stored->wifi.ssid.view() == SSID);
    REQUIRE(world.storage.stored->wifi.password.view() == PASSWORD);

    REQUIRE(reachesScreen(world, Screen::deviceClaim, 30s));
    REQUIRE_FALSE(world.phone.advertising());
    REQUIRE(world.backend.lastDeviceId == World::DEVICE_ID);
    REQUIRE(world.display.secondLine == sct::VirtualBackend::CLAIM_CODE);

    REQUIRE(world.backend.claim(world.display.secondLine));
    world.backend.configure(
        {.language = configuration::settings::Language::polish,
         .screensaverScreen = configuration::settings::ScreensaverScreen::sensors,
         .homeScreen = configuration::settings::HomeScreen::sensors});
    REQUIRE(reachesScreen(world, Screen::mainMenu, 30s));
    REQUIRE(world.runUntil(
        [&world]
        { return world.storage.stored->preferences.language == configuration::settings::Language::polish; },
        1s));
    REQUIRE(world.storage.stored->preferences.homeScreen == configuration::settings::HomeScreen::sensors);
    REQUIRE(world.storage.stored->wifi.ssid.view() == SSID);

    // The applied revision is reported back, so nothing is written again.
    const auto writes = world.storage.writeCount;
    world.run(2min);
    REQUIRE(world.backend.lastKnownRevision == world.backend.revision);
    REQUIRE(world.storage.writeCount == writes);
    REQUIRE(world.restart.count == 0U);
}

TEST_CASE("Server address from the phone is stored and used", "[sct][server]")
{
    World world{};
    REQUIRE(world.pairPhone());
    REQUIRE(world.phone.submit(SSID, PASSWORD, "https://my.server"));
    REQUIRE(reachesScreen(world, Screen::deviceClaim, 30s));

    REQUIRE(world.storage.stored->serverUrl.view() == "https://my.server");
    REQUIRE(world.backend.lastUrl == "https://my.server/api/v1/device/configuration");

    // Settings received later must not erase the address.
    REQUIRE(world.backend.claim(world.display.secondLine));
    world.backend.configure({.language = configuration::settings::Language::polish});
    REQUIRE(world.runUntil(
        [&world]
        { return world.storage.stored->preferences.language == configuration::settings::Language::polish; },
        30s));
    REQUIRE(world.storage.stored->serverUrl.view() == "https://my.server");
}

TEST_CASE("Empty server field selects the firmware default", "[sct][server]")
{
    World world{};
    REQUIRE(world.pairPhone());
    REQUIRE(world.phone.submit(SSID, PASSWORD));
    REQUIRE(reachesScreen(world, Screen::deviceClaim, 30s));
    REQUIRE(world.storage.stored->serverUrl.empty());
    REQUIRE(world.backend.lastUrl == "https://default.example/api/v1/device/configuration");
}

TEST_CASE("Device without any server address works locally and sends nothing", "[sct][server]")
{
    World world{provisionedConfiguration(), {}, ""};
    world.run(5min);
    REQUIRE(world.wifi.connected());
    REQUIRE(world.backend.requestCount == 0U);
    REQUIRE(world.display.screen == Screen::mainMenu);
}

TEST_CASE("Knowing the device ID gives an impostor nothing", "[sct][zero_trust]")
{
    World world{};
    REQUIRE(world.pairPhone());
    REQUIRE(world.phone.submit(SSID, PASSWORD));
    REQUIRE(reachesScreen(world, Screen::deviceClaim, 30s));

    cloud::device_api::ConfigurationRequest forged{};
    REQUIRE(forged.deviceId.assign(world.backend.lastDeviceId));
    const std::string forgedAuthorization = "Bearer " + std::string(64U, '0');

    // Before the claim: the impostor gets a different code than the one on the display.
    const auto pending = world.backend.answer(forgedAuthorization, forged);
    REQUIRE(pending.kind == cloud::device_api::ResponseKind::awaitingClaim);
    REQUIRE(pending.claimCode.view() != std::string_view{world.display.secondLine});

    // After the claim: still no access to the owner's configuration.
    REQUIRE(world.backend.claim(world.display.secondLine));
    REQUIRE(world.backend.answer(forgedAuthorization, forged).kind == cloud::device_api::ResponseKind::awaitingClaim);
    REQUIRE(world.backend.answer(world.backend.lastAuthorization, forged).kind ==
            cloud::device_api::ResponseKind::configured);
}

TEST_CASE("Every server receives its own device credential", "[sct][zero_trust]")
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

TEST_CASE("Changing only Wi-Fi keeps the device credential", "[sct][zero_trust]")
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

TEST_CASE("Configuration without a credential gets one before contacting the server", "[sct][zero_trust]")
{
    auto migrated = provisionedConfiguration();
    migrated.deviceCredential = {};
    World world{migrated};
    REQUIRE(world.runUntil([&world] { return world.backend.requestCount > 0U; }, 10s));
    REQUIRE_FALSE(world.storage.stored->deviceCredential.empty());
    REQUIRE(world.backend.lastAuthorization ==
            cloud::device_api::makeAuthorization(world.storage.stored->deviceCredential).view());
}

TEST_CASE("Unsaved credential keeps the device off the server", "[sct][zero_trust][fault]")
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

TEST_CASE("Invalid server address is rejected before Wi-Fi is touched", "[sct][server]")
{
    World world{};
    REQUIRE(world.pairPhone());
    REQUIRE(world.phone.submit(SSID, PASSWORD, "http://my.server"));
    world.run(10ms);
    REQUIRE(world.phone.lastStatus().error == ProvisioningError::invalidServerUrl);
    REQUIRE(world.wifi.connectCount == 0U);
    REQUIRE_FALSE(world.storage.stored.has_value());
}

TEST_CASE("Wrong Wi-Fi password is reported and can be corrected", "[sct][fault]")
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

TEST_CASE("Unknown network is reported as not found", "[sct][fault]")
{
    World world{};
    REQUIRE(world.pairPhone());
    REQUIRE(world.phone.submit("other-network", PASSWORD));
    REQUIRE(reachesPhase(world, ProvisioningPhase::connecting, 1s));
    REQUIRE(reachesPhase(world, ProvisioningPhase::awaitingCredentials, 45s));
    REQUIRE(world.phone.lastStatus().error == ProvisioningError::accessPointNotFound);
}

TEST_CASE("Failed pairing rotates the passkey", "[sct][security]")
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

TEST_CASE("Unused passkey expires after the pairing window", "[sct][security]")
{
    World world{};
    REQUIRE(world.runUntil([&world] { return world.display.secondLine.size() == 6U; }, 5s));
    const auto firstPasskey = world.display.secondLine;

    world.run(5min + 1s);

    REQUIRE(world.phone.advertising());
    REQUIRE(world.display.secondLine != firstPasskey);
}

TEST_CASE("Bluetooth loss during verification does not abort provisioning", "[sct][fault]")
{
    World world{};
    REQUIRE(world.pairPhone());
    REQUIRE(world.phone.submit(SSID, PASSWORD));
    world.run(500ms);
    world.phone.drop();

    REQUIRE(world.runUntil([&world] { return world.storage.stored.has_value(); }, 10s));
    REQUIRE(reachesScreen(world, Screen::deviceClaim, 30s));
}

TEST_CASE("Storage failure is reported without rebooting the device", "[sct][fault]")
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

TEST_CASE("Unavailable Bluetooth is retried without a reboot loop", "[sct][fault]")
{
    World world{};
    world.phone.failStart = true;
    world.run(1min);
    REQUIRE(world.phone.startCount >= 5U);
    REQUIRE(world.restart.count == 0U);

    world.phone.failStart = false;
    REQUIRE(world.pairPhone());
}

TEST_CASE("Bluetooth stack failure during a session recovers with a new passkey", "[sct][fault]")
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

TEST_CASE("Bluetooth stack failure during a rejected attempt restarts the transport", "[sct][fault]")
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

TEST_CASE("Malformed commands and write floods cannot crash the device", "[sct][security]")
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

TEST_CASE("Server outage keeps Wi-Fi and recovers automatically", "[sct][fault][cloud]")
{
    World world{provisionedConfiguration()};
    world.backend.online = false;
    world.run(3min);
    REQUIRE(world.wifi.connected());
    REQUIRE(world.wifi.connectCount == 1U);
    REQUIRE(world.backend.requestCount < 20U);

    world.backend.online = true;
    REQUIRE(reachesScreen(world, Screen::deviceClaim, 6min));
    REQUIRE(world.restart.count == 0U);
}

TEST_CASE("Corrupted server response is never applied", "[sct][fault][cloud]")
{
    World world{provisionedConfiguration()};
    world.backend.claimed = true;
    world.backend.corruptResponses = true;
    world.backend.configure({.language = configuration::settings::Language::polish});
    world.run(1min);
    REQUIRE(world.storage.writeCount == 0U);

    world.backend.corruptResponses = false;
    REQUIRE(world.runUntil([&world] { return world.storage.writeCount == 1U; }, 6min));
    REQUIRE(world.storage.stored->preferences.language == configuration::settings::Language::polish);
}

TEST_CASE("Configured device skips Bluetooth and reconnects after link loss", "[sct][wifi]")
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

TEST_CASE("Expired reconfiguration restores the stored network", "[sct][wifi]")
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

TEST_CASE("Dismissed claim screen does not come back for the same code", "[sct][cloud]")
{
    World world{provisionedConfiguration()};
    REQUIRE(reachesScreen(world, Screen::deviceClaim, 30s));
    world.input.press(sct::VirtualInput::Event::back);
    REQUIRE(reachesScreen(world, Screen::mainMenu, 1s));
    world.run(30s);
    REQUIRE(world.display.screen == Screen::mainMenu);
}

TEST_CASE("Main menu works after the server selects it as the home screen", "[sct][cloud][display]")
{
    auto stored = provisionedConfiguration();
    stored.preferences.homeScreen = configuration::settings::HomeScreen::tankLevel;
    World world{stored};
    world.backend.settings = stored.preferences;
    world.backend.claimed = true;
    REQUIRE(reachesScreen(world, Screen::tankLevel, 30s));

    world.backend.configure({.homeScreen = configuration::settings::HomeScreen::mainMenu});
    REQUIRE(reachesScreen(world, Screen::mainMenu, 2min));
    world.input.press(sct::VirtualInput::Event::select);
    REQUIRE(reachesScreen(world, Screen::sensors, 1s));
}

TEST_CASE("Display wakes up in the main menu when it became the home screen", "[sct][cloud][display]")
{
    auto stored = provisionedConfiguration();
    stored.preferences = {
        .screensaverScreen = configuration::settings::ScreensaverScreen::sensors,
        .homeScreen = configuration::settings::HomeScreen::tankLevel};
    World world{stored};
    world.backend.settings = stored.preferences;
    world.backend.claimed = true;
    REQUIRE(reachesScreen(world, Screen::tankLevel, 30s));
    REQUIRE(reachesScreen(world, Screen::sensors, 2min));

    world.backend.configure(
        {.screensaverScreen = configuration::settings::ScreensaverScreen::sensors,
         .homeScreen = configuration::settings::HomeScreen::mainMenu});
    REQUIRE(world.runUntil(
        [&world]
        { return world.storage.stored->preferences.homeScreen == configuration::settings::HomeScreen::mainMenu; },
        2min));
    world.input.press(sct::VirtualInput::Event::back);
    REQUIRE(reachesScreen(world, Screen::mainMenu, 1s));
    world.input.press(sct::VirtualInput::Event::select);
    REQUIRE(reachesScreen(world, Screen::sensors, 1s));
}

TEST_CASE("Server can change the log level and change it back", "[sct][rnd_flags]")
{
    World world{provisionedConfiguration()};
    REQUIRE(world.logLevel.get() == Severity::info);
    REQUIRE(enableRemoteTrace(world));

    world.backend.flags = {};
    REQUIRE(world.runUntil([&world] { return world.logLevel.get() == Severity::info; }, 2min));
}

TEST_CASE("Flag expires even if the server keeps repeating it", "[sct][rnd_flags]")
{
    World world{provisionedConfiguration()};
    REQUIRE(enableRemoteTrace(world));

    world.run(9min);
    REQUIRE(world.logLevel.get() == Severity::trace);
    world.run(2min);
    REQUIRE(world.logLevel.get() == Severity::info);
    world.run(10min);
    REQUIRE(world.logLevel.get() == Severity::info);
}

TEST_CASE("Flag expires without a network", "[sct][rnd_flags][fault]")
{
    World world{provisionedConfiguration()};
    REQUIRE(enableRemoteTrace(world));

    world.wifi.accessPointOnline = false;
    world.wifi.loseLink();
    world.run(11min);
    REQUIRE(world.logLevel.get() == Severity::info);
    REQUIRE(world.restart.count == 0U);
}

TEST_CASE("Unclaimed device ignores flags", "[sct][rnd_flags][security]")
{
    World world{provisionedConfiguration()};
    REQUIRE(world.backend.flags.add({.id = std::to_underlying(FlagId::logUpload), .value = 1U}));
    REQUIRE(reachesScreen(world, Screen::deviceClaim, 30s));
    world.run(1min);
    REQUIRE(world.backend.logRequestCount == 0U);
}

TEST_CASE("Logs are uploaded only while the flag is on", "[sct][rnd_flags][logs]")
{
    World world{provisionedConfiguration()};
    world.backend.claimed = true;
    world.run(2min);
    REQUIRE(world.backend.logRequestCount == 0U);

    REQUIRE(world.backend.flags.add({.id = std::to_underlying(FlagId::logUpload), .value = 1U}));
    REQUIRE(world.runUntil(
        [&world] { return world.backend.receivedLogs.contains("log_upload=1"); }, 2min));

    // Something worth logging happens; the log arrives after the link is back.
    world.wifi.loseLink();
    REQUIRE(world.runUntil([&world] { return world.wifi.connected(); }, 1min));
    world.run(2min);
    REQUIRE(world.backend.receivedLogs.contains(" WiFiAO "));
    REQUIRE_FALSE(world.backend.receivedLogs.contains(PASSWORD));

    world.backend.flags = {};
    world.run(2min);
    const auto uploads = world.backend.logRequestCount;
    world.wifi.loseLink();
    world.run(3min);
    REQUIRE(world.backend.logRequestCount == uploads);
}

TEST_CASE("Refused logs do not disturb configuration sync", "[sct][rnd_flags][logs][fault]")
{
    World world{provisionedConfiguration()};
    world.backend.claimed = true;
    world.backend.acceptLogs = false;
    REQUIRE(world.backend.flags.add({.id = std::to_underlying(FlagId::logUpload), .value = 1U}));
    world.run(10min);

    // One attempt per successful poll, not one every few seconds.
    REQUIRE(world.backend.logRequestCount > 0U);
    REQUIRE(world.backend.logRequestCount <= world.backend.requestCount);
    REQUIRE(world.backend.requestCount >= 9U);

    // The refused batch is kept and delivered later.
    world.backend.acceptLogs = true;
    world.run(2min);
    REQUIRE(world.backend.receivedLogs.contains("log_upload=1"));

    world.backend.configure({.language = configuration::settings::Language::polish});
    REQUIRE(world.runUntil(
        [&world]
        { return world.storage.stored->preferences.language == configuration::settings::Language::polish; },
        2min));
}
