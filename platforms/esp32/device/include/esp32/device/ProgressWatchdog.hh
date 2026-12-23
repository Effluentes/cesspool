#pragma once

#include <esp_err.h>
#include <esp_task_wdt.h>

namespace esp32::device
{
    // One named user of the ESP-IDF task watchdog. ESP-IDF allocates its entry in start().
    // start() must return before the first report().
    class ProgressWatchdog final
    {
    public:
        ProgressWatchdog() = default;
        ProgressWatchdog(ProgressWatchdog const &) = delete;
        ProgressWatchdog &operator=(ProgressWatchdog const &) = delete;

        void start(char const *name) noexcept
        {
            ESP_ERROR_CHECK(esp_task_wdt_add_user(name, &user_));
        }

        void report() noexcept
        {
            ESP_ERROR_CHECK(esp_task_wdt_reset_user(user_));
        }

    private:
        esp_task_wdt_user_handle_t user_{nullptr};
    };
} // namespace esp32::device
