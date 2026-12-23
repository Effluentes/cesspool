#include <catch2/catch_test_macros.hpp>

#include <configuration/configuration/Configuration.hh>

#include <string>
#include <string_view>

using configuration::Configuration;
using configuration::HomeScreen;
using configuration::Language;
using configuration::ScreensaverScreen;

TEST_CASE("Default configuration is valid and opens the main menu", "[configuration][unit]")
{
    const Configuration value{};
    REQUIRE(configuration::isValid(value));
    REQUIRE(value.preferences.language == Language::english);
    REQUIRE(value.preferences.screensaverScreen == ScreensaverScreen::disabled);
    REQUIRE(value.preferences.homeScreen == HomeScreen::mainMenu);
    REQUIRE(value.wifi.ssid.empty());
    REQUIRE(value.serverUrl.empty());
    REQUIRE(value.deviceCredential.empty());
}

TEST_CASE("Persisted enum values never change", "[configuration][unit]")
{
    // These numbers are stored in flash and sent by the server.
    STATIC_REQUIRE(static_cast<int>(Language::english) == 0);
    STATIC_REQUIRE(static_cast<int>(Language::polish) == 1);
    STATIC_REQUIRE(static_cast<int>(ScreensaverScreen::disabled) == 0);
    STATIC_REQUIRE(static_cast<int>(ScreensaverScreen::sensors) == 1);
    STATIC_REQUIRE(static_cast<int>(ScreensaverScreen::tankLevel) == 2);
    STATIC_REQUIRE(static_cast<int>(HomeScreen::mainMenu) == 0);
    STATIC_REQUIRE(static_cast<int>(HomeScreen::sensors) == 1);
    STATIC_REQUIRE(static_cast<int>(HomeScreen::tankLevel) == 2);
}

TEST_CASE("Configuration with an unknown option is invalid", "[configuration][unit]")
{
    Configuration value{};

    SECTION("language")
    {
        value.preferences.language = Language::count;
        REQUIRE_FALSE(configuration::isValid(value));
        value.preferences.language = static_cast<Language>(0xFFU);
    }
    SECTION("screensaver")
    {
        value.preferences.screensaverScreen = ScreensaverScreen::count;
        REQUIRE_FALSE(configuration::isValid(value));
        value.preferences.screensaverScreen = static_cast<ScreensaverScreen>(0xFFU);
    }
    SECTION("home screen")
    {
        value.preferences.homeScreen = HomeScreen::count;
        REQUIRE_FALSE(configuration::isValid(value));
        value.preferences.homeScreen = static_cast<HomeScreen>(0xFFU);
    }
    SECTION("server address")
    {
        REQUIRE(value.serverUrl.assign("https://my.server"));
        REQUIRE(configuration::isValid(value));
        REQUIRE(value.serverUrl.assign("http://my.server"));
    }

    REQUIRE_FALSE(configuration::isValid(value));
}

TEST_CASE("Server address must be an HTTPS base address", "[configuration][server_url][unit]")
{
    for (const std::string_view accepted :
         {"https://my.server",
          "https://my.server/",
          "https://my.server:8443",
          "https://my.server:8443/cesspool",
          "https://192.168.1.10/base/path"})
    {
        CAPTURE(accepted);
        REQUIRE(configuration::isValidServerUrl(accepted));
    }

    for (const std::string_view rejected :
         {"",
          "my.server",
          "http://my.server",
          "HTTPS://my.server",
          " https://my.server",
          "https://",
          "https:///path",
          "https://:8443",
          "https://my.server:",
          "https://my.server:/path",
          "https://my.server:abc",
          "https://my.server:0",
          "https://my.server:65536",
          "https://my.server:000443",
          "https://my.server:443:443",
          "https://user@my.server",
          "https://my.server?a=b",
          "https://my.server/#part",
          "https://my server",
          "https://my.server/\r\nHost: other",
          "https://my.server\\path",
          "https://my.server/\"quoted\"",
          "https://my.server/<tag>",
          "https://my.server/\x7F",
          "https://my.server/\xC5\x82"})
    {
        CAPTURE(rejected);
        REQUIRE_FALSE(configuration::isValidServerUrl(rejected));
    }
}

TEST_CASE("Server address length is limited", "[configuration][server_url][unit]")
{
    std::string url{"https://"};
    url.resize(configuration::MAX_SERVER_URL_LENGTH, 'a');
    REQUIRE(configuration::isValidServerUrl(url));
    url.push_back('a');
    REQUIRE_FALSE(configuration::isValidServerUrl(url));
}

TEST_CASE("Device credential is empty only when every byte is zero", "[configuration][unit]")
{
    configuration::DeviceCredential credential{};
    REQUIRE(credential.empty());

    credential.bytes.back() = 1U;
    REQUIRE_FALSE(credential.empty());
    REQUIRE_FALSE(credential == configuration::DeviceCredential{});
}
