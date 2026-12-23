#pragma once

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
    // KY-040 rotary encoder with a push button, plus HOME and BACK; all active low.
    //
    // Encoder changes are decoded in a GPIO interrupt, so fast turns are not lost while another
    // task is busy. A 10 ms timer samples the buttons and reports everything to the listener from
    // the esp_timer task.
    class EncoderAndButtons final : public ::human_machine_interface::interface::InputDevice
    {
    public:
        using Error = ::human_machine_interface::interface::InputError;

        EncoderAndButtons() noexcept = default;
        EncoderAndButtons(EncoderAndButtons const &) = delete;
        EncoderAndButtons &operator=(EncoderAndButtons const &) = delete;

        void setListener(::human_machine_interface::interface::InputListener &listener) noexcept override;
        [[nodiscard]] std::expected<void, Error> start() noexcept override;

    private:
        struct Button
        {
            gpio_num_t pin;
            ::human_machine_interface::interface::InputEvent event;
            ::human_machine_interface::ButtonDebouncer debouncer{};
        };

        static void onEncoderChange(void *context);
        static void onSampleTimer(void *context);

        [[nodiscard]] esp_err_t initialize() noexcept;
        void sample() noexcept;

        ::human_machine_interface::interface::InputListener *listener_{nullptr};
        esp_timer_handle_t timer_{nullptr};
        ::human_machine_interface::QuadratureDecoder decoder_{}; // Interrupt only.
        std::atomic<int> steps_{0};                              // Positive is clockwise.
        std::array<Button, 3U> buttons_{{
            {.pin = GPIO_NUM_18, .event = ::human_machine_interface::interface::InputEvent::select},
            {.pin = GPIO_NUM_27, .event = ::human_machine_interface::interface::InputEvent::back},
            {.pin = GPIO_NUM_26, .event = ::human_machine_interface::interface::InputEvent::home}}};
    };
} // namespace esp32::human_machine_interface
