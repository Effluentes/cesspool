#pragma once

#include <monitoring/level/Level.hh>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace monitoring::level
{
    struct Step
    {
        std::uint64_t index{};
        Input input{};
        Decision decision{};
        constexpr bool operator==(Step const &) const = default;
    };

    struct Difference
    {
        Step original{};
        Decision candidate{};
    };

    // A single writer owns both the decision state and its history. No views into event storage.
    template <std::size_t Capacity>
    class Recorder final
    {
        static_assert(Capacity > 0U);

    public:
        [[nodiscard]] constexpr Step const &apply(Input input) noexcept
        {
            auto const next = decide(current_, input, BASELINE);
            auto &slot = history_[write_];
            if (size_ == Capacity)
            {
                initial_ = slot.decision.state;
            }
            else
            {
                ++size_;
            }
            slot = {++count_, input, next};
            current_ = next.state;
            write_ = (write_ + 1U) % Capacity;
            return slot;
        }

        [[nodiscard]] constexpr State const &initial() const noexcept { return initial_; }
        [[nodiscard]] constexpr State const &current() const noexcept { return current_; }
        [[nodiscard]] constexpr std::size_t size() const noexcept { return size_; }
        [[nodiscard]] static constexpr auto version() noexcept { return BASELINE.version; }

        // Chronological order even after wrap. Replaying a changed policy on a retained window
        // asks "what if we switched here?", not "what if we had run it since boot?".
        template <typename Visitor>
        constexpr void visit(Visitor visitor) const
        {
            auto offset = (write_ + Capacity - size_) % Capacity;
            for (std::size_t i = 0U; i < size_; ++i)
            {
                visitor(history_[offset]);
                offset = (offset + 1U) % Capacity;
            }
        }

        [[nodiscard]] constexpr std::optional<Difference> compare(Policy candidate) const noexcept
        {
            auto state = initial_;
            std::optional<Difference> first{};
            visit([&](Step const &step)
            {
                auto const result = decide(state, step.input, candidate);
                if (!first && result != step.decision)
                {
                    first = Difference{step, result};
                }
                state = result.state;
            });
            return first;
        }

    private:
        std::array<Step, Capacity> history_{};
        State initial_{};
        State current_{};
        std::size_t write_{};
        std::size_t size_{};
        std::uint64_t count_{};
    };
} // namespace monitoring::level
