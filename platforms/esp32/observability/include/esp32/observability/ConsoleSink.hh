#pragma once

#include <esp32/observability/MonotonicClock.hh>
#include <observability/logs/Concepts.hh>
#include <observability/logs/LogRecord.hh>

namespace esp32::observability
{
    // Prints log records on the serial console through ESP_LOG*.
    class ConsoleSink final
    {
    public:
        explicit ConsoleSink(MonotonicClock const &clock) noexcept;

        ConsoleSink(ConsoleSink const &) = delete;
        ConsoleSink &operator=(ConsoleSink const &) = delete;

        void write(::observability::logs::LogRecord const &record) noexcept;

    private:
        MonotonicClock const &clock_;
    };

    static_assert(::observability::logs::LogSink<ConsoleSink>);
} // namespace esp32::observability
