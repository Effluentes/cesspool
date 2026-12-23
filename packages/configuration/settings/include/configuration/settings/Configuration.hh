#pragma once

#include <device/identity/DeviceCredential.hh>
#include <foundation/core/FixedString.hh>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>
#include <type_traits>

namespace configuration::settings
{
    inline constexpr std::size_t MAX_WIFI_SSID_LENGTH = 32U;
    inline constexpr std::size_t MAX_WIFI_PASSWORD_LENGTH = 64U;
    inline constexpr std::size_t MAX_SERVER_URL_LENGTH = 128U;

    using ServerUrl = foundation::core::FixedString<MAX_SERVER_URL_LENGTH>;

    enum class Language : std::uint8_t
    {
        english = 0,
        polish,
        // Persisted numeric values: append new languages before count; do not reorder.
        count
    };

    enum class ScreensaverScreen : std::uint8_t
    {
        disabled = 0,
        sensors,
        tankLevel,
        // Persisted values: append new options before count; do not reorder.
        count
    };

    enum class HomeScreen : std::uint8_t
    {
        mainMenu = 0,
        sensors,
        tankLevel,
        // Persisted values: append new options before count; do not reorder.
        count
    };

    struct WifiConfiguration
    {
        foundation::core::FixedString<MAX_WIFI_SSID_LENGTH> ssid{};
        foundation::core::FixedString<MAX_WIFI_PASSWORD_LENGTH> password{};
    };

    // What the user can change in the menu of the device or on the server.
    struct UserPreferences
    {
        Language language{Language::english};
        ScreensaverScreen screensaverScreen{ScreensaverScreen::disabled};
        HomeScreen homeScreen{HomeScreen::mainMenu};

        [[nodiscard]] constexpr bool operator==(UserPreferences const &) const noexcept = default;
    };

    struct Configuration
    {
        UserPreferences preferences{};
        WifiConfiguration wifi{};
        // Base address chosen by the user; empty selects the firmware default.
        ServerUrl serverUrl{};
        device::identity::DeviceCredential deviceCredential{};
    };

    [[nodiscard]] constexpr bool isValid(Language value) noexcept
    {
        return static_cast<std::uint8_t>(value) < static_cast<std::uint8_t>(Language::count);
    }

    [[nodiscard]] constexpr bool isValid(ScreensaverScreen value) noexcept
    {
        return static_cast<std::uint8_t>(value) <
               static_cast<std::uint8_t>(ScreensaverScreen::count);
    }

    [[nodiscard]] constexpr bool isValid(HomeScreen value) noexcept
    {
        return static_cast<std::uint8_t>(value) < static_cast<std::uint8_t>(HomeScreen::count);
    }

    [[nodiscard]] constexpr bool isValid(UserPreferences const &value) noexcept
    {
        return isValid(value.language) && isValid(value.screensaverScreen) && isValid(value.homeScreen);
    }

    // Decimal port number from 1 to 65535.
    [[nodiscard]] constexpr bool isValidPort(std::string_view text) noexcept
    {
        constexpr std::size_t MAX_DIGITS = 5U;
        if (text.empty() || text.size() > MAX_DIGITS)
        {
            return false;
        }
        std::uint32_t port = 0U;
        for (const char digit : text)
        {
            if (digit < '0' || digit > '9')
            {
                return false;
            }
            port = port * 10U + static_cast<std::uint32_t>(digit - '0');
        }
        return port >= 1U && port <= std::numeric_limits<std::uint16_t>::max();
    }

    // Accepts "https://host[:port][/path]". Plain HTTP is refused because device settings and
    // claim codes would travel unprotected. User info, queries and fragments are refused too.
    [[nodiscard]] constexpr bool isValidServerUrl(std::string_view url) noexcept
    {
        constexpr std::string_view SCHEME = "https://";
        if (url.size() > MAX_SERVER_URL_LENGTH || !url.starts_with(SCHEME))
        {
            return false;
        }

        const auto address = url.substr(SCHEME.size());
        const auto authority = address.substr(0U, address.find('/'));
        const auto colon = authority.find(':');
        const bool validPort = colon == std::string_view::npos || isValidPort(authority.substr(colon + 1U));
        return !authority.substr(0U, colon).empty() && validPort &&
               std::ranges::all_of(
                   address,
                   [](char ch) noexcept
                   {
                       constexpr std::string_view FORBIDDEN = "@?#\\\"<>";
                       return ch > ' ' && ch <= '~' && !FORBIDDEN.contains(ch);
                   });
    }

    [[nodiscard]] constexpr bool isValid(Configuration const &value) noexcept
    {
        return isValid(value.preferences) &&
               (value.serverUrl.empty() || isValidServerUrl(value.serverUrl.view()));
    }

    static_assert(std::is_trivially_copyable_v<Configuration>);
    static_assert(std::is_trivially_destructible_v<Configuration>);
} // namespace configuration::settings
