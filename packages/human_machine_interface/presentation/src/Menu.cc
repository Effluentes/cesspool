#include <human_machine_interface/presentation/Menu.hh>

namespace human_machine_interface::presentation
{
    std::optional<display::interface::DisplayScreen> screensaverTarget(configuration::settings::ScreensaverScreen screen) noexcept
    {
        switch (screen)
        {
        case configuration::settings::ScreensaverScreen::sensors:
            return display::interface::DisplayScreen::sensors;
        case configuration::settings::ScreensaverScreen::tankLevel:
            return display::interface::DisplayScreen::tankLevel;
        case configuration::settings::ScreensaverScreen::disabled:
        case configuration::settings::ScreensaverScreen::count:
        default:
            return std::nullopt;
        }
    }

    display::interface::DisplayScreen toDisplayScreen(configuration::settings::HomeScreen screen) noexcept
    {
        switch (screen)
        {
        case configuration::settings::HomeScreen::mainMenu:
            return display::interface::DisplayScreen::mainMenu;
        case configuration::settings::HomeScreen::sensors:
            return display::interface::DisplayScreen::sensors;
        case configuration::settings::HomeScreen::tankLevel:
        case configuration::settings::HomeScreen::count:
        default:
            return display::interface::DisplayScreen::tankLevel;
        }
    }
} // namespace human_machine_interface::presentation
