#include <esp32/human_machine_interface/input/EncoderAndButtons.hh>

#include <cstdint>
#include <utility>

namespace esp32::human_machine_interface
{
    namespace
    {
        using ::human_machine_interface::input::interface::InputEvent;

        using board::ENCODER_CLOCK_PIN;
        using board::ENCODER_DATA_PIN;

        // Pins that can only be inputs have no pull-up resistor either.
        static_assert(
            GPIO_IS_VALID_OUTPUT_GPIO(ENCODER_CLOCK_PIN) && GPIO_IS_VALID_OUTPUT_GPIO(ENCODER_DATA_PIN) &&
                GPIO_IS_VALID_OUTPUT_GPIO(board::ENCODER_BUTTON_PIN) &&
                GPIO_IS_VALID_OUTPUT_GPIO(board::BUTTONS_CONFIRM_PIN) &&
                GPIO_IS_VALID_OUTPUT_GPIO(board::BUTTONS_BACK_PIN),
            "rnd_flags.yaml: encoder and buttons need pins with a pull-up resistor");

        constexpr std::uint64_t SAMPLE_PERIOD_US = 10'000U;

        [[nodiscard]] esp_err_t configureInputs(std::uint64_t pins, gpio_int_type_t interrupt) noexcept
        {
            gpio_config_t config{};
            config.pin_bit_mask = pins;
            config.mode = GPIO_MODE_INPUT;
            config.pull_up_en = GPIO_PULLUP_ENABLE;
            config.pull_down_en = GPIO_PULLDOWN_DISABLE;
            config.intr_type = interrupt;
            return gpio_config(&config);
        }

        [[nodiscard]] constexpr std::uint64_t maskOf(gpio_num_t pin) noexcept
        {
            return std::uint64_t{1U} << static_cast<unsigned>(pin);
        }
    } // namespace

    void EncoderAndButtons::setListener(::human_machine_interface::input::interface::InputListener &listener) noexcept
    {
        listener_ = &listener;
    }

    std::expected<void, EncoderAndButtons::Error> EncoderAndButtons::start() noexcept
    {
        if (initialize() != ESP_OK)
        {
            return std::unexpected(Error::initializationFailed);
        }
        return {};
    }

    esp_err_t EncoderAndButtons::initialize() noexcept
    {
        std::uint64_t buttonPins = 0U;
        for (auto const &button : buttons_)
        {
            buttonPins |= maskOf(button.pin);
        }
        if (const auto result = configureInputs(buttonPins, GPIO_INTR_DISABLE); result != ESP_OK)
        {
            return result;
        }
        if (const auto result = configureInputs(
                maskOf(ENCODER_CLOCK_PIN) | maskOf(ENCODER_DATA_PIN), GPIO_INTR_ANYEDGE);
            result != ESP_OK)
        {
            return result;
        }

        // Another driver may already have installed the shared service.
        if (const auto result = gpio_install_isr_service(0); result != ESP_OK && result != ESP_ERR_INVALID_STATE)
        {
            return result;
        }
        for (const auto pin : {ENCODER_CLOCK_PIN, ENCODER_DATA_PIN})
        {
            if (const auto result = gpio_isr_handler_add(pin, &EncoderAndButtons::onEncoderChange, this);
                result != ESP_OK)
            {
                return result;
            }
        }

        esp_timer_create_args_t arguments{};
        arguments.callback = &EncoderAndButtons::onSampleTimer;
        arguments.arg = this;
        arguments.dispatch_method = ESP_TIMER_TASK;
        arguments.name = "input";
        arguments.skip_unhandled_events = true;
        if (const auto result = esp_timer_create(&arguments, &timer_); result != ESP_OK)
        {
            return result;
        }
        return esp_timer_start_periodic(timer_, SAMPLE_PERIOD_US);
    }

    // Both encoder pins use this handler on one core, so it never runs twice at the same time.
    void EncoderAndButtons::onEncoderChange(void *context)
    {
        auto &self = *static_cast<EncoderAndButtons *>(context);
        const auto step = self.decoder_.update(
            gpio_get_level(ENCODER_CLOCK_PIN) != 0, gpio_get_level(ENCODER_DATA_PIN) != 0);
        self.steps_.fetch_add(std::to_underlying(step), std::memory_order_relaxed);
    }

    void EncoderAndButtons::onSampleTimer(void *context)
    {
        static_cast<EncoderAndButtons *>(context)->sample();
    }

    void EncoderAndButtons::sample() noexcept
    {
        const int steps = steps_.exchange(0, std::memory_order_relaxed);
        if (listener_ == nullptr)
        {
            return;
        }
        const auto direction = steps > 0 ? InputEvent::next : InputEvent::previous;
        for (int remaining = steps > 0 ? steps : -steps; remaining > 0; --remaining)
        {
            listener_->onInput(direction);
        }
        for (auto &button : buttons_)
        {
            if (button.debouncer.sample(gpio_get_level(button.pin) == 0))
            {
                listener_->onInput(button.event);
            }
        }
    }
} // namespace esp32::human_machine_interface
