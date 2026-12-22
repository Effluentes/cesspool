#pragma once

#include <cstdint>
#include <string>

namespace configuration
{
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
        std::string ssid;
        std::string password;
    };

    struct Configuration
    {
        Language language = Language::english;
        ScreensaverScreen screensaverScreen = ScreensaverScreen::disabled;
        HomeScreen homeScreen = HomeScreen::tank_level;
        WifiConfiguration wifi;
    };
}