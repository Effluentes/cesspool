#pragma once

#include <human_machine_interface/display/interface/Display.hh>
#include <memory>

namespace esp32::human_machine_interface
{
    using ::human_machine_interface::interface::DisplayScreen;
    using ::human_machine_interface::interface::DisplayInput;

    class Display : public ::human_machine_interface::interface::Display
    {
    public:
        Display();
        ~Display() override;

        void showScreen(DisplayScreen screen, std::uint8_t selectedItem = 0U) override;
        DisplayInput readInput() override;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl_;

        void clearScreen();
        void showErrorScreen();
        void showSplashScreen();
        void showPostSplashScreen();
        void showMainMenuScreen(std::uint8_t selectedItem);
        void showSensorsScreen();
        void showSettingsScreen(std::uint8_t selectedItem);
        void showHomeScreenSettings(std::uint8_t selectedItem);
        void showTankLevelScreen();
        void showFirstConfigurationScreen();
    };
}