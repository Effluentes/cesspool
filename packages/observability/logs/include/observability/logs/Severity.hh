#pragma once

#include <cstdint>
#include <utility>

namespace observability::logs
{
    // Numeric values match OpenTelemetry Logs Data Model SeverityNumber directly,
    // making OTLP serialization a direct cast with zero lookup overhead.
    enum class Severity : std::uint8_t
    {
        Trace = 1,
        Debug = 5,
        Info = 9,
        Warn = 13,
        Error = 17,
        Fatal = 21,
    };

    [[nodiscard]] constexpr std::uint8_t otelSeverityNumber(Severity s) noexcept
    {
        return std::to_underlying(s);
    }

    [[nodiscard]] constexpr const char *otelSeverityText(Severity s) noexcept
    {
        switch (s)
        {
        case Severity::Trace:
            return "TRACE";
        case Severity::Debug:
            return "DEBUG";
        case Severity::Info:
            return "INFO";
        case Severity::Warn:
            return "WARN";
        case Severity::Error:
            return "ERROR";
        case Severity::Fatal:
            return "FATAL";
        default:
            return "UNSPECIFIED";
        }
    }
} // namespace observability::logs
