#pragma once

#include <cstdint>
#include <expected>
#include <span>

namespace human_machine_interface::interface
{
    enum class DisplayError : std::uint8_t
    {
        InitializationFailed
    };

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
        FIRST_CONFIGURATION,
        DEVICE_CLAIM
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

        [[nodiscard]] virtual std::expected<void, DisplayError> init() noexcept
        {
            return {};
        }

        virtual void showScreen(
            DisplayScreen screen,
            DisplayContent const &content,
            std::uint8_t selectedItem = 0U) = 0;
        [[nodiscard]] virtual DisplayInput readInput() = 0;
    };
} // namespace human_machine_interface::interface
