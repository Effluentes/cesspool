#pragma once

#include <cstdint>
#include <observability/logs/Concepts.hh>
#include <observability/logs/Emitter.hh>
#include <observability/logs/LogRecord.hh>

namespace esp32::observability
{
    // Monotonic microsecond clock backed by esp_timer_get_time().
    class Esp32MonotonicClock final
    {
    public:
        [[nodiscard]] std::uint64_t nowUs() const noexcept;
    };

    // Zero-heap OpenTelemetry-aligned console sink backed by ESP-IDF ESP_LOG*.
    class Esp32ConsoleSink final
    {
    public:
        explicit Esp32ConsoleSink(Esp32MonotonicClock const &clock) noexcept;

        Esp32ConsoleSink(Esp32ConsoleSink const &) = delete;
        Esp32ConsoleSink &operator=(Esp32ConsoleSink const &) = delete;

        void write(::observability::logs::LogRecord const &record) noexcept;

        [[nodiscard]] ::observability::logs::LogEmitter emitter() noexcept
        {
            return ::observability::logs::LogEmitter::bind(*this);
        }

    private:
        Esp32MonotonicClock const &clock_;
    };

    static_assert(::observability::logs::MonotonicClock<Esp32MonotonicClock>);
    static_assert(::observability::logs::LogSink<Esp32ConsoleSink>);
} // namespace esp32::observability
