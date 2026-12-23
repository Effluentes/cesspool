#include <catch2/catch_test_macros.hpp>

#include <observability/logs/Logger.hh>
#include <observability/logs/RingSink.hh>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace
{
    using namespace observability::logs;

    struct ManualClock
    {
        std::uint64_t now{0U};

        [[nodiscard]] std::uint64_t nowUs() const noexcept
        {
            return now;
        }
    };

    // Hands out a new key each time and checks that the same key comes back.
    struct CheckedCriticalSection
    {
        std::uint32_t entries{0U};
        std::uint32_t depth{0U};
        bool misused{false};

        [[nodiscard]] std::uint32_t enter() noexcept
        {
            misused = misused || depth != 0U;
            ++depth;
            return ++entries;
        }

        void exit(std::uint32_t key) noexcept
        {
            misused = misused || depth != 1U || key != entries;
            --depth;
        }
    };

    template <std::size_t Slots>
    using Sink = RingSink<ManualClock, CheckedCriticalSection, Slots>;

    LogRecord numbered(std::uint32_t value)
    {
        LogRecord record{};
        record.token = value;
        return record;
    }
} // namespace

TEST_CASE("Ring sink returns records in order with timestamps", "[observability][ring_sink][unit]")
{
    ManualClock clock{};
    CheckedCriticalSection lock{};
    Sink<4U> sink{clock, lock};
    REQUIRE_FALSE(sink.pop().has_value());

    // More rounds than slots, so the indexes wrap around.
    for (std::uint32_t round = 0U; round < 10U; ++round)
    {
        CAPTURE(round);
        clock.now = 1000U + round;
        sink.write(numbered(2U * round));
        sink.write(numbered((2U * round) + 1U));

        const auto first = sink.pop();
        const auto second = sink.pop();
        REQUIRE(first.has_value());
        REQUIRE(second.has_value());
        REQUIRE(first->token == 2U * round);
        REQUIRE(second->token == (2U * round) + 1U);
        REQUIRE(first->timestampUs == clock.now);
        REQUIRE_FALSE(sink.pop().has_value());
    }
    REQUIRE(sink.takeDropped() == 0U);
}

TEST_CASE("Full ring sink keeps old records and counts lost ones", "[observability][ring_sink][unit]")
{
    ManualClock clock{};
    CheckedCriticalSection lock{};
    Sink<3U> sink{clock, lock}; // One slot stays free: two records fit.
    for (std::uint32_t value = 1U; value <= 5U; ++value)
    {
        sink.write(numbered(value));
    }

    REQUIRE(sink.takeDropped() == 3U);
    REQUIRE(sink.takeDropped() == 0U);
    REQUIRE(sink.pop()->token == 1U);

    // A freed slot is usable again.
    sink.write(numbered(6U));
    REQUIRE(sink.pop()->token == 2U);
    REQUIRE(sink.pop()->token == 6U);
    REQUIRE(sink.takeDropped() == 0U);
}

TEST_CASE("Ring sink drains at most the requested number of records", "[observability][ring_sink][unit]")
{
    ManualClock clock{};
    CheckedCriticalSection lock{};
    Sink<8U> sink{clock, lock};
    for (std::uint32_t value = 1U; value <= 5U; ++value)
    {
        sink.write(numbered(value));
    }

    std::vector<std::uint32_t> seen{};
    const auto consume = [&seen](LogRecord const &record) { seen.push_back(record.token); };
    REQUIRE(sink.drain(consume, 0U) == 0U);
    REQUIRE(sink.drain(consume, 2U) == 2U);
    REQUIRE(seen == std::vector<std::uint32_t>{1U, 2U});
    REQUIRE(sink.drain(consume, 10U) == 3U);
    REQUIRE(seen == std::vector<std::uint32_t>{1U, 2U, 3U, 4U, 5U});
}

TEST_CASE("Ring sink always leaves its critical section", "[observability][ring_sink][unit]")
{
    ManualClock clock{};
    CheckedCriticalSection lock{};
    Sink<2U> sink{clock, lock};
    sink.write(numbered(1U));
    sink.write(numbered(2U)); // Dropped.
    (void)sink.pop();
    (void)sink.pop(); // Empty.
    (void)sink.takeDropped();

    REQUIRE(lock.entries == 5U);
    REQUIRE(lock.depth == 0U);
    REQUIRE_FALSE(lock.misused);
}

TEST_CASE("Logger writes through the ring sink", "[observability][ring_sink][unit]")
{
    ManualClock clock{.now = 42000U};
    CheckedCriticalSection lock{};
    Sink<4U> sink{clock, lock};
    const Logger logger{ModuleScope{"Test", 77U}, LogEmitter::bind(sink)};
    logger.warn("Attempt {}", 2U);

    const auto record = sink.pop();
    REQUIRE(record.has_value());
    REQUIRE(record->timestampUs == 42000U);
    REQUIRE(record->severity == Severity::warn);
    REQUIRE(record->moduleId == 77U);
    REQUIRE(record->args[0U].v.u == 2U);
}
