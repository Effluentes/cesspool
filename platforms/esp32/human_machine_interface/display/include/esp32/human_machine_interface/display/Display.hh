#pragma once

#include <human_machine_interface/display/interface/Display.hh>
#include <memory>

namespace esp32::human_machine_interface
{
    using ::human_machine_interface::interface::DisplayScreen;
    using ::human_machine_interface::interface::DisplayInput;
    using ::human_machine_interface::interface::DisplayContent;

    class Display : public ::human_machine_interface::interface::Display
    {
    public:
        Display();
        ~Display() override;

        void showScreen(
            DisplayScreen screen,
            DisplayContent const &content,
            std::uint8_t selectedItem = 0U) override;
        DisplayInput readInput() override;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl_;

        void clearScreen();
        void showErrorScreen(DisplayContent const &content);
        void showSplashScreen(DisplayContent const &content);
        void showPostSplashScreen(DisplayContent const &content);
        void showMainMenuScreen(DisplayContent const &content, std::uint8_t selectedItem);
        void showSensorsScreen(DisplayContent const &content);
        void showSettingsScreen(DisplayContent const &content, std::uint8_t selectedItem);
        void showLanguageSettingsScreen(DisplayContent const &content, std::uint8_t selectedItem);
        void showHomeScreenSettings(DisplayContent const &content, std::uint8_t selectedItem);
        void showTankLevelScreen(DisplayContent const &content);
        void showFirstConfigurationScreen(DisplayContent const &content);
    };
}