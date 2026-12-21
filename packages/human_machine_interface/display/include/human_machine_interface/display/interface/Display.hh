#pragma once

#include <cstdint>
#include <span>

namespace human_machine_interface::interface
{
    enum class DisplayScreen
    {
        ERROR,
        SPLASH,
        POST_SPLASH,
        MAIN_MENU,
        SENSORS,
        SETTINGS,
        SCREENSAVER_SETTINGS,
        LANGUAGE_SETTINGS,
        HOME_SCREEN_SETTINGS,
        TANK_LEVEL,
        FIRST_CONFIGURATION
    };

    enum class DisplayInput : std::uint8_t
    {
        NONE,
        NEXT,
        PREVIOUS,
        SELECT,
        BACK,
        HOME
    };

    struct DisplayContent
    {
        const char *title{};
        const char *firstLine{};
        const char *secondLine{};
        std::span<const char *const> menuItems{};
    };

    class Display
    {
    public:
        virtual ~Display() = default;

        virtual void showScreen(
            DisplayScreen,
            DisplayContent const &,
            std::uint8_t selectedItem = 0U) = 0;
        virtual DisplayInput readInput() = 0;
    };
}
