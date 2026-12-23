#pragma once

#include <cstdint>
#include <utility>

namespace observability::logs
{
    // Numeric values match OpenTelemetry Logs Data Model SeverityNumber directly,
    // making OTLP serialization a direct cast with zero lookup overhead.
    enum class Severity : std::uint8_t
    {
        trace = 1,
        debug = 5,
        info = 9,
        warn = 13,
        error = 17,
        fatal = 21,
    };

    [[nodiscard]] constexpr std::uint8_t otelSeverityNumber(Severity s) noexcept
    {
        return std::to_underlying(s);
    }

    [[nodiscard]] constexpr const char *otelSeverityText(Severity s) noexcept
    {
        switch (s)
        {
        case Severity::trace:
            return "TRACE";
        case Severity::debug:
            return "DEBUG";
        case Severity::info:
            return "INFO";
        case Severity::warn:
            return "WARN";
        case Severity::error:
            return "ERROR";
        case Severity::fatal:
            return "FATAL";
        default:
            return "UNSPECIFIED";
        }
    }
} // namespace observability::logs
