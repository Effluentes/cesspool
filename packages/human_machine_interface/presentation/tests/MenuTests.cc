#include <catch2/catch_test_macros.hpp>

#include <human_machine_interface/presentation/Menu.hh>

#include <optional>
#include <utility>

namespace
{
    using configuration::settings::HomeScreen;
    using configuration::settings::ScreensaverScreen;
    using human_machine_interface::display::interface::DisplayScreen;
    using namespace human_machine_interface::presentation;
} // namespace

TEST_CASE("Menu selection wraps around at both ends", "[presentation][menu][unit]")
{
    STATIC_REQUIRE(moveSelection(0U, 3U, Direction::next) == 1U);
    STATIC_REQUIRE(moveSelection(2U, 3U, Direction::next) == 0U);
    STATIC_REQUIRE(moveSelection(2U, 3U, Direction::previous) == 1U);
    STATIC_REQUIRE(moveSelection(0U, 3U, Direction::previous) == 2U);
    STATIC_REQUIRE(moveSelection(0U, 1U, Direction::next) == 0U);
    STATIC_REQUIRE(moveSelection(0U, 1U, Direction::previous) == 0U);
    STATIC_REQUIRE(moveSelection(5U, 0U, Direction::next) == 0U);
}

TEST_CASE("Menus have one entry per option", "[presentation][menu][unit]")
{
    REQUIRE(menuItemCount(DisplayScreen::mainMenu) == std::to_underlying(MainMenuItem::count));
    REQUIRE(menuItemCount(DisplayScreen::settings) == std::to_underlying(SettingsItem::count));
    REQUIRE(menuItemCount(DisplayScreen::languageSettings) ==
            std::to_underlying(configuration::settings::Language::count));
    REQUIRE(menuItemCount(DisplayScreen::screensaverSettings) == std::to_underlying(ScreensaverScreen::count));
    REQUIRE(menuItemCount(DisplayScreen::homeScreenSettings) == std::to_underlying(HomeScreen::count));
    REQUIRE(menuItemCount(DisplayScreen::tankLevel) == 0U);
}

TEST_CASE("Every home screen setting has its own screen", "[presentation][menu][unit]")
{
    REQUIRE(toDisplayScreen(HomeScreen::mainMenu) == DisplayScreen::mainMenu);
    REQUIRE(toDisplayScreen(HomeScreen::sensors) == DisplayScreen::sensors);
    REQUIRE(toDisplayScreen(HomeScreen::tankLevel) == DisplayScreen::tankLevel);
}

TEST_CASE("Screensaver shows the configured screen", "[presentation][menu][unit]")
{
    REQUIRE(screensaverTarget(ScreensaverScreen::sensors) == DisplayScreen::sensors);
    REQUIRE(screensaverTarget(ScreensaverScreen::tankLevel) == DisplayScreen::tankLevel);
    REQUIRE_FALSE(screensaverTarget(ScreensaverScreen::disabled).has_value());
    REQUIRE_FALSE(screensaverTarget(static_cast<ScreensaverScreen>(0xFFU)).has_value());
}
