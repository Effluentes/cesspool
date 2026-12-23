#pragma once

#include <human_machine_interface/display/interface/Display.hh>

namespace esp32::human_machine_interface
{
    using ::human_machine_interface::interface::DisplayContent;
    using ::human_machine_interface::interface::DisplayError;
    using ::human_machine_interface::interface::DisplayInput;
    using ::human_machine_interface::interface::DisplayScreen;

    class Display final : public ::human_machine_interface::interface::Display
    {
    public:
        Display() noexcept = default;
        ~Display() override = default;

        Display(Display const &) = delete;
        Display &operator=(Display const &) = delete;
        Display(Display &&) = delete;
        Display &operator=(Display &&) = delete;

        [[nodiscard]] std::expected<void, DisplayError> init() noexcept override;

        void showScreen(
            DisplayScreen screen,
            DisplayContent const &content,
            std::uint8_t selectedItem = 0U) override;
        [[nodiscard]] DisplayInput readInput() override;

    private:
        void showCenteredMessageScreen(DisplayContent const &content);
        void showMenuScreen(DisplayContent const &content, std::uint8_t selectedItem);
        void showSensorsScreen(DisplayContent const &content);
        void showTankLevelScreen(DisplayContent const &content);
        void showFirstConfigurationScreen(DisplayContent const &content);
    };
} // namespace esp32::human_machine_interface
