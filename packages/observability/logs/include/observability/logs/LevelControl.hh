#pragma once

#include <observability/logs/Severity.hh>

#include <atomic>

namespace observability::logs
{
    // Severity threshold shared by every logger of one sink; may be changed from any task.
    class LevelControl final
    {
    public:
        void set(Severity severity) noexcept
        {
            level_.store(severity, std::memory_order_relaxed);
        }

        [[nodiscard]] Severity get() const noexcept
        {
            return level_.load(std::memory_order_relaxed);
        }

    private:
        std::atomic<Severity> level_{Severity::info};
    };
} // namespace observability::logs
