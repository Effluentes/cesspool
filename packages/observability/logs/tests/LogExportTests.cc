#include <catch2/catch_test_macros.hpp>

#include <observability/logs/CaptureSink.hh>
#include <observability/logs/LogBatch.hh>
#include <observability/logs/Logger.hh>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>

namespace
{
    using namespace observability::logs;

    struct CountingSink
    {
        std::size_t count{0U};

        void write(LogRecord const &) noexcept
        {
            ++count;
        }
    };

    struct FixedClock
    {
        [[nodiscard]] std::uint64_t nowUs() const noexcept
        {
            return 42U;
        }
    };

    struct NoLock
    {
        [[nodiscard]] std::uint32_t enter() noexcept
        {
            return 0U;
        }
        void exit(std::uint32_t) noexcept {}
    };

    LogRecord sampleRecord()
    {
        LogRecord record{};
        record.timestampUs = 1234567U;
        record.severity = Severity::warn;
        record.scopeName = "WiFiAO";
        record.format = "Retry in {} ms";
        record.argCount = 1U;
        record.args[0U] = makeArg(500U);
        return record;
    }

    constexpr std::size_t SAMPLE_LINE_LENGTH = 36U;

    template <std::size_t Capacity>
    std::string textOf(LogBatch<Capacity> const &batch)
    {
        const auto bytes = batch.bytes();
        std::string text(bytes.size(), '\0');
        std::ranges::transform(
            bytes, text.begin(), [](std::byte value) { return std::to_integer<char>(value); });
        return text;
    }
} // namespace

TEST_CASE("Log batch has a fixed text format", "[observability][log_batch][unit]")
{
    LogBatch<256U> batch{};
    REQUIRE(batch.empty());
    REQUIRE(batch.appendDropped(3U));
    REQUIRE(batch.append(sampleRecord()));
    REQUIRE(textOf(batch) == "dropped 3\n1234567 WARN WiFiAO Retry in 500 ms\n");

    batch.clear();
    REQUIRE(batch.empty());
    REQUIRE(batch.bytes().empty());

    LogRecord anonymous{};
    anonymous.format = "text";
    REQUIRE(batch.append(anonymous));
    REQUIRE(textOf(batch) == "0 INFO - text\n");
}

TEST_CASE("Log batch stores complete lines only", "[observability][log_batch][unit]")
{
    LogBatch<SAMPLE_LINE_LENGTH> exact{};
    REQUIRE(exact.append(sampleRecord()));
    REQUIRE(exact.bytes().size() == SAMPLE_LINE_LENGTH);
    REQUIRE_FALSE(exact.append(sampleRecord()));
    REQUIRE_FALSE(exact.appendDropped(1U));
    REQUIRE(exact.bytes().size() == SAMPLE_LINE_LENGTH);

    LogBatch<SAMPLE_LINE_LENGTH - 1U> small{};
    REQUIRE_FALSE(small.append(sampleRecord()));
    REQUIRE(small.empty());
}

TEST_CASE("Capture sink records only while it is asked to", "[observability][capture_sink][unit]")
{
    CountingSink console{};
    const FixedClock clock{};
    NoLock lock{};
    CaptureSink<CountingSink, FixedClock, NoLock, 4U> sink{console, clock, lock};
    const Logger logger{ModuleScope{"Test", 77U}, LogEmitter::bind(sink)};

    logger.info("before");
    REQUIRE_FALSE(sink.next().has_value());

    sink.setCapturing(true);
    logger.info("during {}", 1U);
    const auto record = sink.next();
    REQUIRE(record.has_value());
    REQUIRE(record->timestampUs == 42U);
    REQUIRE(record->args[0U].v.u == 1U);

    // The console always receives everything.
    REQUIRE(console.count == 2U);
}

TEST_CASE("Capture sink starts every session empty", "[observability][capture_sink][unit]")
{
    CountingSink console{};
    const FixedClock clock{};
    NoLock lock{};
    CaptureSink<CountingSink, FixedClock, NoLock, 4U> sink{console, clock, lock};

    sink.setCapturing(true);
    for (std::size_t index = 0U; index < 5U; ++index)
    {
        sink.write(sampleRecord());
    }
    // Switching on again does not lose anything.
    sink.setCapturing(true);
    REQUIRE(sink.next().has_value());

    sink.setCapturing(false);
    sink.setCapturing(true);
    REQUIRE_FALSE(sink.next().has_value());
    REQUIRE(sink.takeDropped() == 0U);
}
