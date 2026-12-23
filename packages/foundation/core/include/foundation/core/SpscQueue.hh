#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <optional>
#include <type_traits>

namespace foundation::core
{
    // One producer, one consumer. The spare slot distinguishes empty from full.
    template <typename T, std::size_t Capacity>
    class SpscQueue final
    {
        static_assert(Capacity > 0U && std::is_trivially_copyable_v<T>);
        static_assert(std::atomic<std::size_t>::is_always_lock_free);

    public:
        [[nodiscard]] bool push(T const &value) noexcept
        {
            auto const write = write_.load(std::memory_order_relaxed);
            auto const next = (write + 1U) % slots_.size();
            if (next == read_.load(std::memory_order_acquire))
            {
                return false;
            }
            slots_[write] = value;
            write_.store(next, std::memory_order_release);
            return true;
        }

        [[nodiscard]] std::optional<T> pop() noexcept
        {
            auto const read = read_.load(std::memory_order_relaxed);
            if (read == write_.load(std::memory_order_acquire))
            {
                return std::nullopt;
            }
            auto const value = slots_[read];
            read_.store((read + 1U) % slots_.size(), std::memory_order_release);
            return value;
        }

    private:
        std::array<T, Capacity + 1U> slots_{};
        std::atomic<std::size_t> write_{};
        std::atomic<std::size_t> read_{};
    };
} // namespace foundation::core
