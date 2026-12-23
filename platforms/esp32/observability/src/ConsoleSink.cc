#include <esp32/observability/ConsoleSink.hh>

#include <array>

#include <esp_log.h>

namespace esp32::observability
{
    ConsoleSink::ConsoleSink(MonotonicClock const &clock) noexcept
        : clock_{clock}
    {
    }

    void ConsoleSink::write(::observability::logs::LogRecord const &record) noexcept
    {
        using ::observability::logs::Severity;

        auto stamped = record;
        if (stamped.timestampUs == 0U)
        {
            stamped.timestampUs = clock_.nowUs();
        }

        const char *const tag = stamped.scopeName != nullptr ? stamped.scopeName : "cesspool";
        std::array<char, 160U> message{};
        (void)::observability::logs::renderMessage(stamped, message);

        // The logger has already filtered by severity. ESP-IDF removes its own debug and verbose
        // messages at compile time, so these two are printed at the info level.
        switch (stamped.severity)
        {
        case Severity::trace:
            ESP_LOGI(tag, "[TRACE] %s", message.data());
            break;
        case Severity::debug:
            ESP_LOGI(tag, "[DEBUG] %s", message.data());
            break;
        case Severity::info:
            ESP_LOGI(tag, "%s", message.data());
            break;
        case Severity::warn:
            ESP_LOGW(tag, "%s", message.data());
            break;
        case Severity::error:
            ESP_LOGE(tag, "%s", message.data());
            break;
        case Severity::fatal:
            ESP_LOGE(tag, "[FATAL] %s", message.data());
            break;
        default:
            ESP_LOGI(tag, "%s", message.data());
            break;
        }
    }
} // namespace esp32::observability
