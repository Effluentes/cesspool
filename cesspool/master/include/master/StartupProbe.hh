#pragma once

#include <esp32/device/BootHealth.hh>
#include <esp32/human_machine_interface/display/Display.hh>
#include <esp32/human_machine_interface/input/EncoderAndButtons.hh>
#include <human_machine_interface/display/interface/Display.hh>
#include <human_machine_interface/input/interface/InputDevice.hh>

#include <cstdint>
#include <expected>

namespace master
{
    namespace display = human_machine_interface::display::interface;
    namespace input = human_machine_interface::input::interface;

    // Decorates the display and the input device: tells BootHealth how far the startup got.
    // Input starts last in orchestrate(). The home screen follows SystemAO's deferred
    // config load and DisplayAO's three-second transition, not just QF::run().
    class StartupProbe final : public display::Display, public input::InputDevice, private input::InputListener
    {
    public:
        explicit StartupProbe(esp32::device::BootHealth &health) noexcept : health_(health) {}
        StartupProbe(StartupProbe const &) = delete;
        StartupProbe &operator=(StartupProbe const &) = delete;

        [[nodiscard]] std::expected<void, display::DisplayError> init() noexcept override
        {
            return display_.init();
        }

        void showScreen(
            display::DisplayScreen screen, display::DisplayContent const &content, std::uint8_t selectedItem) override
        {
            using enum display::DisplayScreen;
            if (screen == error)
            {
                health_.startupFailed();
            }
            display_.showScreen(screen, content, selectedItem);
            if (screen == mainMenu || screen == sensors || screen == tankLevel)
            {
                health_.homeRendered();
            }
        }

        void setListener(input::InputListener &listener) noexcept override
        {
            listener_ = &listener;
            input_.setListener(*this);
        }

        [[nodiscard]] std::expected<void, input::InputError> start() noexcept override
        {
            const auto result = input_.start();
            if (result.has_value())
            {
                health_.inputStarted();
            }
            return result;
        }

    private:
        void onInput(input::InputEvent event) noexcept override
        {
#ifdef CESSPOOL_BENCH_OTA
            if (event == input::InputEvent::back)
            {
                health_.backPressed();
            }
#endif
            listener_->onInput(event);
        }

        esp32::device::BootHealth &health_;
        esp32::human_machine_interface::Display display_{};
        esp32::human_machine_interface::EncoderAndButtons input_{};
        input::InputListener *listener_{nullptr};
    };
} // namespace master
