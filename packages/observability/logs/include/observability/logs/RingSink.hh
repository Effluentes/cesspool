#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "observability/logs/Concepts.hh"

namespace observability::logs
{
    // Hot-path ring buffer sink: stamps monotonic timestamp, copies record, returns immediately.
    // Zero allocation, zero I/O. Explicit overflow policy: drop newest and increment drop counter.
    // Usable capacity is N - 1 (one slot distinguishes full from empty).
    template <MonotonicClock Clock, CriticalSection Cs, std::size_t N>
    class RingSink final
    {
        static_assert(N >= 2U, "Ring buffer capacity must be at least 2");

    public:
        RingSink(Clock const &clock, Cs &cs) noexcept
            : clock_{clock},
              cs_{cs}
        {
        }

        RingSink(RingSink const &) = delete;
        RingSink &operator=(RingSink const &) = delete;

        void write(LogRecord const &record) noexcept
        {
            const std::uint64_t ts = clock_.nowUs();
            const std::uint32_t key = cs_.enter();
            const std::size_t next = (head_ + 1U) % N;
            if (next == tail_)
            {
                ++dropped_;
            }
            else
            {
                buf_[head_] = record;
                buf_[head_].timestampUs = ts;
                head_ = next;
            }
            cs_.exit(key);
        }

        [[nodiscard]] std::optional<LogRecord> pop() noexcept
        {
            std::optional<LogRecord> out{};
            const std::uint32_t key = cs_.enter();
            if (tail_ != head_)
            {
                out = buf_[tail_];
                tail_ = (tail_ + 1U) % N;
            }
            cs_.exit(key);
            return out;
        }

        [[nodiscard]] std::uint32_t takeDropped() noexcept
        {
            const std::uint32_t key = cs_.enter();
            const std::uint32_t dropped = dropped_;
            dropped_ = 0U;
            cs_.exit(key);
            return dropped;
        }

        // Bounded drain per call to avoid starving higher-priority tasks.
        template <typename Consumer>
        std::size_t drain(Consumer &&consume, std::size_t maxRecords) noexcept
        {
            std::size_t count = 0U;
            while (count < maxRecords)
            {
                auto record = pop();
                if (!record.has_value())
                {
                    break;
                }
                consume(*record);
                ++count;
            }
            return count;
        }

    private:
        Clock const &clock_;
        Cs &cs_;
        std::array<LogRecord, N> buf_{};
        std::size_t head_{0U};
        std::size_t tail_{0U};
        std::uint32_t dropped_{0U};
    };
} // namespace observability::logs
