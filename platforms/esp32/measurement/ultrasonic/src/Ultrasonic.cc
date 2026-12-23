#include <esp32/measurement/Ultrasonic.hh>

#include <esp32/board/Pins.hh>

#include <driver/gpio.h>
#include <esp_rom_sys.h>
#include <esp_timer.h>

namespace esp32::measurement
{
    namespace
    {
        constexpr auto TRIGGER = board::ULTRASONIC_TRIGGER_PIN;
        constexpr auto ECHO = board::ULTRASONIC_ECHO_PIN;
        static_assert(
            GPIO_IS_VALID_OUTPUT_GPIO(TRIGGER),
            "rnd_flags.yaml: ultrasonic.trigger needs a pin that can be an output");

        [[nodiscard]] std::optional<std::int64_t> waitForEcho(int target, std::int64_t deadline) noexcept
        {
            for (;;)
            {
                const auto level = gpio_get_level(ECHO);
                const auto now = esp_timer_get_time();
                if (now >= deadline)
                {
                    return std::nullopt;
                }
                if (level == target)
                {
                    return now;
                }
            }
        }
    } // namespace

    bool Ultrasonic::init() const noexcept
    {
        gpio_config_t config{};
        config.pin_bit_mask = std::uint64_t{1U} << ECHO;
        config.mode = GPIO_MODE_INPUT;
        if (gpio_config(&config) != ESP_OK || gpio_set_level(TRIGGER, 0U) != ESP_OK)
        {
            return false;
        }
        config.pin_bit_mask = std::uint64_t{1U} << TRIGGER;
        config.mode = GPIO_MODE_OUTPUT;
        return gpio_config(&config) == ESP_OK;
    }

    std::optional<std::uint32_t> Ultrasonic::measure() noexcept
    {
        constexpr std::int64_t MIN_INTERVAL_US = 60'000;
        constexpr std::int64_t TIMEOUT_US = 15'000;
        constexpr std::int64_t EMPTY_MM = 2100;
        constexpr std::int64_t FULL_MM = 2000;

        if (esp_timer_get_time() < nextTriggerUs_ || gpio_get_level(ECHO) != 0 ||
            gpio_set_level(TRIGGER, 1U) != ESP_OK)
        {
            return std::nullopt;
        }
        esp_rom_delay_us(10U);
        if (gpio_set_level(TRIGGER, 0U) != ESP_OK)
        {
            return std::nullopt;
        }
        const auto triggered = esp_timer_get_time();
        nextTriggerUs_ = triggered + MIN_INTERVAL_US;
        const auto deadline = triggered + TIMEOUT_US;
        const auto rise = waitForEcho(1, deadline);
        if (!rise)
        {
            return std::nullopt;
        }
        const auto fall = waitForEcho(0, deadline);
        if (!fall)
        {
            return std::nullopt;
        }

        // Round the one-way distance in mm at 343 m/s; never clamp a bad echo to a valid level.
        const auto distance = ((*fall - *rise) * 343 + 1000) / 2000;
        if (distance < EMPTY_MM - FULL_MM || distance > EMPTY_MM)
        {
            return std::nullopt;
        }
        return static_cast<std::uint32_t>(EMPTY_MM - distance);
    }
} // namespace esp32::measurement
