#include <human_machine_interface/presentation/Menu.hh>

namespace human_machine_interface::presentation
{
    std::optional<interface::DisplayScreen> screensaverTarget(configuration::ScreensaverScreen screen) noexcept
    {
        switch (screen)
        {
        case configuration::ScreensaverScreen::sensors:
            return interface::DisplayScreen::sensors;
        case configuration::ScreensaverScreen::tankLevel:
            return interface::DisplayScreen::tankLevel;
        case configuration::ScreensaverScreen::disabled:
        case configuration::ScreensaverScreen::count:
        default:
            return std::nullopt;
        }
    }

    interface::DisplayScreen toDisplayScreen(configuration::HomeScreen screen) noexcept
    {
        switch (screen)
        {
        case configuration::HomeScreen::mainMenu:
            return interface::DisplayScreen::mainMenu;
        case configuration::HomeScreen::sensors:
            return interface::DisplayScreen::sensors;
        case configuration::HomeScreen::tankLevel:
        case configuration::HomeScreen::count:
        default:
            return interface::DisplayScreen::tankLevel;
        }
    }
} // namespace human_machine_interface::presentation
