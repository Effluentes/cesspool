#pragma once

#include <configuration/configuration/Configuration.hh>
#include <human_machine_interface/display/interface/Display.hh>

#include <cstdint>
#include <optional>

namespace human_machine_interface::presentation
{
    // Order of the entries on the screen.
    enum class MainMenuItem : std::uint8_t
    {
        sensors = 0,
        settings,
        count
    };

    enum class SettingsItem : std::uint8_t
    {
        homeScreen = 0,
        language,
        screensaver,
        reset,
        factoryReset,
        update,
        count
    };

    enum class Direction : std::uint8_t
    {
        next,
        previous
    };

    // Moves by one entry and wraps around at both ends.
    [[nodiscard]] constexpr std::uint8_t moveSelection(
        std::uint8_t selection, std::uint8_t itemCount, Direction direction) noexcept
    {
        if (itemCount == 0U)
        {
            return 0U;
        }
        if (direction == Direction::next)
        {
            return static_cast<std::uint8_t>((selection + 1U) % itemCount);
        }
        return static_cast<std::uint8_t>((selection == 0U ? itemCount : selection) - 1U);
    }

    // Entries of a menu screen; zero for a screen without a menu.
    [[nodiscard]] std::uint8_t menuItemCount(interface::DisplayScreen screen) noexcept;

    // Empty when the screensaver is switched off.
    [[nodiscard]] std::optional<interface::DisplayScreen> screensaverTarget(
        configuration::ScreensaverScreen screen) noexcept;

    [[nodiscard]] interface::DisplayScreen toDisplayScreen(configuration::HomeScreen screen) noexcept;
} // namespace human_machine_interface::presentation
