#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

namespace sandbox
{
    // Deterministic virtual time: no real sleeping, identical results on every run.
    class VirtualClock final
    {
    public:
        using Action = std::function<void()>;

        void schedule(std::chrono::milliseconds delay, Action action)
        {
            pending_.push_back({now_ + delay, nextId_++, std::move(action)});
        }

        void advanceOneMillisecond()
        {
            now_ += std::chrono::milliseconds{1};
            for (;;)
            {
                const auto due = std::ranges::min_element(
                    pending_,
                    [](Entry const &left, Entry const &right)
                    { return std::pair{left.due, left.id} < std::pair{right.due, right.id}; });
                if (due == pending_.end() || due->due > now_)
                {
                    return;
                }
                // Detach first: an action may schedule more work.
                auto action = std::move(due->action);
                pending_.erase(due);
                action();
            }
        }

        [[nodiscard]] std::chrono::milliseconds now() const noexcept
        {
            return now_;
        }

    private:
        struct Entry
        {
            std::chrono::milliseconds due;
            std::uint64_t id;
            Action action;
        };

        std::chrono::milliseconds now_{0};
        std::uint64_t nextId_{0U};
        std::vector<Entry> pending_{};
    };
} // namespace sandbox
