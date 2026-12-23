#pragma once

#include <observability/logs/LogRecord.hh>

#include <cstdint>
#include <optional>

namespace observability::logs::interface
{
    // Recorded log entries waiting for an exporter. Callable from any task.
    class LogSource
    {
    public:
        virtual ~LogSource() = default;

        // Recording is off until requested; switching it on starts with an empty buffer.
        virtual void setCapturing(bool enabled) noexcept = 0;
        [[nodiscard]] virtual std::optional<LogRecord> next() noexcept = 0;
        // Number of entries lost since the last call.
        [[nodiscard]] virtual std::uint32_t takeDropped() noexcept = 0;
    };
} // namespace observability::logs::interface
