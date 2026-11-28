#pragma once

#include <cstdint>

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

    class Display
    {
    public:
        virtual ~Display() = default;

        virtual void showScreen(DisplayScreen, std::uint8_t selectedItem = 0U) = 0;
        virtual DisplayInput readInput() = 0;
    };
}
