#pragma once

#include <configuration/rnd_flags/FlagDefinition.hh>
#include <configuration/rnd_flags/FlagOverrides.hh>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>

namespace configuration::rnd_flags
{
    // Current flag values. Overrides live in RAM only and expire on the device itself, so a
    // forgotten override ends even without a server.
    template <auto const &Definitions>
    class FlagStore final
    {
    public:
        static constexpr std::size_t SIZE = Definitions.size();
        using Values = std::array<std::uint8_t, SIZE>;

        // Replaces all overrides; unknown flags and values are ignored. Repeating an override
        // never extends it: after it has expired, the server has to drop or change it first.
        // Returns true when at least one value changed.
        [[nodiscard]] constexpr bool synchronize(FlagOverrides const &overrides) noexcept
        {
            const auto before = values();
            for (std::size_t index = 0U; index < SIZE; ++index)
            {
                update(entries_[index], Definitions[index], overrides);
            }
            return values() != before;
        }

        // Returns true when at least one override expired.
        [[nodiscard]] constexpr bool elapse(std::chrono::seconds duration) noexcept
        {
            bool expired = false;
            for (auto &entry : entries_)
            {
                if (entry.state != State::counting)
                {
                    continue;
                }
                entry.remaining -= duration;
                if (entry.remaining <= std::chrono::seconds::zero())
                {
                    entry.state = State::expired;
                    expired = true;
                }
            }
            return expired;
        }

        // True while elapse() has to be called.
        [[nodiscard]] constexpr bool counting() const noexcept
        {
            return std::ranges::any_of(
                entries_, [](Entry const &entry) noexcept { return entry.state == State::counting; });
        }

        [[nodiscard]] constexpr std::uint8_t value(std::size_t index) const noexcept
        {
            const auto &entry = entries_[index];
            const bool active = entry.state == State::counting || entry.state == State::unlimited;
            return active ? entry.value : Definitions[index].defaultValue;
        }

        [[nodiscard]] constexpr Values values() const noexcept
        {
            Values result{};
            for (std::size_t index = 0U; index < SIZE; ++index)
            {
                result[index] = value(index);
            }
            return result;
        }

    private:
        enum class State : std::uint8_t
        {
            absent,
            unlimited,
            counting,
            expired
        };

        struct Entry
        {
            State state{State::absent};
            std::uint8_t value{0U};
            std::chrono::seconds remaining{0};
        };

        static constexpr void update(
            Entry &entry, FlagDefinition const &definition, FlagOverrides const &overrides) noexcept
        {
            const auto items = overrides.items();
            const auto request = std::ranges::find_if(
                items,
                [&definition](FlagOverride const &item) noexcept
                { return item.id == definition.id && definition.accepts(item.value); });
            if (request == items.end())
            {
                entry = {};
                return;
            }

            const auto limit = lifetime(definition, std::chrono::seconds{request->remainingSeconds});
            const bool limited = limit > std::chrono::seconds::zero();
            if (entry.state == State::absent || entry.value != request->value)
            {
                entry = {
                    .state = limited ? State::counting : State::unlimited,
                    .value = request->value,
                    .remaining = limit};
            }
            else if (entry.state == State::unlimited && limited)
            {
                entry.state = State::counting;
                entry.remaining = limit;
            }
            else if (entry.state == State::counting && limited)
            {
                entry.remaining = std::min(entry.remaining, limit);
            }
        }

        // The shorter limit wins; zero means that a side sets no limit.
        [[nodiscard]] static constexpr std::chrono::seconds lifetime(
            FlagDefinition const &definition, std::chrono::seconds requested) noexcept
        {
            constexpr auto NONE = std::chrono::seconds::zero();
            if (definition.expiresAfter == NONE)
            {
                return requested;
            }
            return requested == NONE ? definition.expiresAfter : std::min(requested, definition.expiresAfter);
        }

        std::array<Entry, SIZE> entries_{};
    };
} // namespace configuration::rnd_flags
