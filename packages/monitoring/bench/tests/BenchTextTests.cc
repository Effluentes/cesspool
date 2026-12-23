#include <catch2/catch_test_macros.hpp>

#include <monitoring/bench/BenchText.hh>
#include <monitoring/level/Level.hh>

#include <chrono>

namespace
{
    using namespace monitoring;
    using namespace std::chrono_literals;

    constexpr level::Input HIGH{level::Kind::sample, 10ms, {0ms, 7U, 1U, {1800}}};
} // namespace

TEST_CASE("Bench input is strict", "[telemetry][bench][unit]")
{
    REQUIRE(bench::FrameReader{"S 10 0 7 1 1800"}.input() == HIGH);
    REQUIRE(bench::response("S 0 7 1 1800") == HIGH.reading);
    for (auto const *line : {"", "S 1 2 3", "S 1 2 3 4 ", "S -1 2 3 4", "S 1 4294967296 1 0", "S 1 2 3 4x"})
    {
        CAPTURE(line);
        CHECK_FALSE(bench::response(line));
    }
}

TEST_CASE("Bench trace includes the complete decision", "[telemetry][bench][unit]")
{
    const auto polled = level::decide({}, {level::Kind::poll, 0ms, {}});
    const auto raised = level::decide(polled.state, HIGH);
    bench::Line line;
    CHECK(line.trace({2U, HIGH, raised}) == "V1 2 S 10 0 7 1 1800 | raised fresh alarm 1800");
}
