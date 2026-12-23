#include "observability/Esp32Logger.hh"

#include <array>
#include <cstdint>
#include <esp_log.h>
#include <esp_timer.h>

namespace esp32::observability
{
    std::uint64_t Esp32MonotonicClock::nowUs() const noexcept
    {
        const auto now = esp_timer_get_time();
        return now > 0 ? static_cast<std::uint64_t>(now) : 0U;
    }

    Esp32ConsoleSink::Esp32ConsoleSink(Esp32MonotonicClock const &clock) noexcept
        : clock_{clock}
    {
    }

    void Esp32ConsoleSink::write(::observability::logs::LogRecord const &record) noexcept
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

        switch (stamped.severity)
        {
        case Severity::Trace:
            ESP_LOGV(tag, "%s", message.data());
            break;
        case Severity::Debug:
            ESP_LOGD(tag, "%s", message.data());
            break;
        case Severity::Info:
            ESP_LOGI(tag, "%s", message.data());
            break;
        case Severity::Warn:
            ESP_LOGW(tag, "%s", message.data());
            break;
        case Severity::Error:
            ESP_LOGE(tag, "%s", message.data());
            break;
        case Severity::Fatal:
            ESP_LOGE(tag, "[FATAL] %s", message.data());
            break;
        default:
            ESP_LOGI(tag, "%s", message.data());
            break;
        }
    }
} // namespace esp32::observability
