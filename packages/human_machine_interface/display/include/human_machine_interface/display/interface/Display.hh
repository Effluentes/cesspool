#pragma once

#include <cstdint>
#include <expected>
#include <span>

namespace human_machine_interface::display::interface
{
    enum class DisplayError : std::uint8_t
    {
        initializationFailed
    };

    enum class DisplayScreen
    {
        error,
        splash,
        postSplash,
        mainMenu,
        sensors,
        settings,
        screensaverSettings,
        languageSettings,
        homeScreenSettings,
        tankLevel,
        firstConfiguration,
        deviceClaim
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
    };
} // namespace human_machine_interface::display::interface
