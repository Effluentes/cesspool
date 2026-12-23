#pragma once

#include <observability/logs/Concepts.hh>
#include <observability/logs/RingSink.hh>
#include <observability/logs/interface/LogSource.hh>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace observability::logs
{
    // Forwards every record to the primary sink and, while capturing, also keeps it for export.
    template <LogSink Primary, MonotonicClock Clock, CriticalSection Cs, std::size_t N>
    class CaptureSink final : public interface::LogSource
    {
    public:
        CaptureSink(Primary &primary, Clock const &clock, Cs &cs) noexcept
            : primary_{primary},
              ring_{clock, cs}
        {
        }

        CaptureSink(CaptureSink const &) = delete;
        CaptureSink &operator=(CaptureSink const &) = delete;

        void write(LogRecord const &record) noexcept
        {
            primary_.write(record);
            if (capturing_.load(std::memory_order_relaxed))
            {
                ring_.write(record);
            }
        }

        void setCapturing(bool enabled) noexcept override
        {
            if (capturing_.exchange(enabled) == enabled)
            {
                return;
            }
            // Drop what is left from an earlier session.
            (void)ring_.drain([](LogRecord const &) noexcept {}, N);
            (void)ring_.takeDropped();
        }

        [[nodiscard]] std::optional<LogRecord> next() noexcept override
        {
            return ring_.pop();
        }

        [[nodiscard]] std::uint32_t takeDropped() noexcept override
        {
            return ring_.takeDropped();
        }

    private:
        Primary &primary_;
        RingSink<Clock, Cs, N> ring_;
        std::atomic<bool> capturing_{false};
    };
} // namespace observability::logs
