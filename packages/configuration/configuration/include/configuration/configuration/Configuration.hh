#pragma once

#include <configuration/configuration/FixedString.hh>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace configuration
{
    inline constexpr std::size_t MAX_WIFI_SSID_LENGTH = 32U;
    inline constexpr std::size_t MAX_WIFI_PASSWORD_LENGTH = 64U;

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
        tank_level,
        // Persisted values: append new options before count; do not reorder.
        count
    };

    enum class HomeScreen : std::uint8_t
    {
        main_menu = 0,
        sensors,
        tank_level,
        // Persisted values: append new options before count; do not reorder.
        count
    };

    struct WifiConfiguration
    {
        FixedString<MAX_WIFI_SSID_LENGTH> ssid{};
        FixedString<MAX_WIFI_PASSWORD_LENGTH> password{};
    };

    struct Configuration
    {
        Language language{Language::english};
        ScreensaverScreen screensaverScreen{ScreensaverScreen::disabled};
        HomeScreen homeScreen{HomeScreen::tank_level};
        WifiConfiguration wifi{};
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

    [[nodiscard]] constexpr bool isValid(Configuration const &value) noexcept
    {
        return isValid(value.language) &&
               isValid(value.screensaverScreen) &&
               isValid(value.homeScreen);
    }

    static_assert(std::is_trivially_copyable_v<Configuration>);
    static_assert(std::is_trivially_destructible_v<Configuration>);
} // namespace configuration
