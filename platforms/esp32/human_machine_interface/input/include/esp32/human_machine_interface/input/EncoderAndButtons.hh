#pragma once

#include <esp32/board/Pins.hh>
#include <human_machine_interface/input/ButtonDebouncer.hh>
#include <human_machine_interface/input/QuadratureDecoder.hh>
#include <human_machine_interface/input/interface/InputDevice.hh>

#include <array>
#include <atomic>
#include <expected>

#include <driver/gpio.h>
#include <esp_err.h>
#include <esp_timer.h>

namespace esp32::human_machine_interface
{
    // Rotary encoder (EC11, KY-040) with a push button, plus CONFIRM and BACK; all active low.
    //
    // Encoder changes are decoded in a GPIO interrupt, so fast turns are not lost while another
    // task is busy. A 10 ms timer samples the buttons and reports everything to the listener from
    // the esp_timer task.
    class EncoderAndButtons final : public ::human_machine_interface::input::interface::InputDevice
    {
    public:
        using Error = ::human_machine_interface::input::interface::InputError;

        EncoderAndButtons() noexcept = default;
        EncoderAndButtons(EncoderAndButtons const &) = delete;
        EncoderAndButtons &operator=(EncoderAndButtons const &) = delete;

        void setListener(::human_machine_interface::input::interface::InputListener &listener) noexcept override;
        [[nodiscard]] std::expected<void, Error> start() noexcept override;

    private:
        using InputEvent = ::human_machine_interface::input::interface::InputEvent;

        struct Button
        {
            gpio_num_t pin;
            InputEvent event;
            ::human_machine_interface::input::ButtonDebouncer debouncer{};
        };

        static void onEncoderChange(void *context);
        static void onSampleTimer(void *context);

        [[nodiscard]] esp_err_t initialize() noexcept;
        void sample() noexcept;

        ::human_machine_interface::input::interface::InputListener *listener_{nullptr};
        esp_timer_handle_t timer_{nullptr};
        ::human_machine_interface::input::QuadratureDecoder decoder_{}; // Interrupt only.
        std::atomic<int> steps_{0};                              // Positive is clockwise.
        std::array<Button, 3U> buttons_{{
            {.pin = board::ENCODER_BUTTON_PIN, .event = InputEvent::select},
            {.pin = board::BUTTONS_CONFIRM_PIN, .event = InputEvent::select},
            {.pin = board::BUTTONS_BACK_PIN, .event = InputEvent::back}}};
    };
} // namespace esp32::human_machine_interface
