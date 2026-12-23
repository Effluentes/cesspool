#include <catch2/catch_test_macros.hpp>

#include <monitoring/level/BenchText.hh>
#include <monitoring/level/SampleWindow.hh>

#include <array>
#include <type_traits>

namespace
{
    using namespace monitoring::level;
    using namespace std::chrono_literals;

    static_assert(!std::is_constructible_v<ValidatedSample, Reading>);

    constexpr Input poll(Time now) { return {Kind::poll, now}; }
    constexpr Input tick(Time now) { return {Kind::tick, now}; }
    constexpr Input reply(Time now, Time request, int mm, std::uint32_t seq = 1U, std::uint32_t boot = 7U)
    {
        return {Kind::sample, now, {request, boot, seq, {mm}}};
    }

    constexpr auto HIGH = reply(10ms, 0ms, 1800);
    constexpr auto ALARM = decide(decide({}, poll(0ms)).state, HIGH).state;
    static_assert(ALARM.alarm && ALARM.quality == Quality::fresh);

    struct Scenario
    {
        char const *name;
        State start;
        Input first;
        Input second;
        Reason reason;
        Quality quality;
        bool alarm;
        int last;
    };

    constexpr std::array CASES{
        Scenario{"no measurement", {}, poll(0ms), tick(4s), Reason::elapsed, Quality::unknown, false, -1},
        Scenario{"raise at threshold", {}, poll(0ms), HIGH, Reason::raised, Quality::fresh, true, 1800},
        Scenario{"below threshold", {}, poll(0ms), reply(1ms, 0ms, 1799), Reason::held, Quality::fresh, false, 1799},
        Scenario{"oscillation", ALARM, poll(1s), reply(1s, 1s, 1501, 2), Reason::held, Quality::fresh, true, 1501},
        Scenario{"clear at threshold", ALARM, poll(1s), reply(1s, 1s, 1500, 2), Reason::cleared, Quality::fresh, false, 1500},
        Scenario{"radio loss", ALARM, tick(2999ms), tick(3s), Reason::expired, Quality::stale, true, 1800},
        Scenario{"reboot", ALARM, poll(1s), reply(1s, 1s, 1900, 1, 8), Reason::held, Quality::fresh, true, 1900},
        Scenario{"duplicate poll reply", ALARM, tick(11ms), reply(12ms, 0ms, 0, 2), Reason::outOfOrder, Quality::fresh, true, 1800},
        Scenario{"old session delayed", ALARM, poll(4s), reply(4s, 0ms, 0), Reason::unmatchedPoll, Quality::stale, true, 1800},
        Scenario{"sequence reused", ALARM, poll(1s), reply(1s, 1s, 0), Reason::outOfOrder, Quality::fresh, true, 1800},
        Scenario{"response too late", ALARM, poll(3s), reply(3750ms, 3s, 0, 2), Reason::late, Quality::stale, true, 1800},
        Scenario{"clock regression", ALARM, tick(4s), tick(2s), Reason::clockRegression, Quality::stale, true, 1800},
        Scenario{"invalid reading", ALARM, poll(4s), reply(4s, 4s, 2001, 2), Reason::invalidReading, Quality::stale, true, 1800},
        Scenario{"fresh recovery", ALARM, poll(4s), reply(4s, 4s, 0, 2), Reason::cleared, Quality::fresh, false, 0}};

    TEST_CASE("Level decisions repeat exactly across named scenarios", "[telemetry]")
    {
        for (auto const &test : CASES)
        {
            DYNAMIC_SECTION(test.name)
            {
                auto const first = decide(test.start, test.first);
                auto const second = decide(first.state, test.second);
                REQUIRE(second.reason == test.reason);
                REQUIRE(second.state.alarm == test.alarm);
                REQUIRE(second.state.quality == test.quality);
                REQUIRE((second.state.last ? second.state.last->level.value : -1) == test.last);
                for (unsigned run = 0U; run < 100U; ++run)
                {
                    auto const a = decide(test.start, test.first);
                    CHECK(a == first);
                    CHECK(decide(a.state, test.second) == second);
                }
            }
        }
    }

    TEST_CASE("Bounded model: only a current low reply can clear a high alarm", "[telemetry][model]")
    {
        // Two sessions, a repeated sequence, missing polls and all delivery orders over four rounds.
        auto const explore = [](auto const &self, State start, unsigned round) -> bool
        {
            if (round == 5U)
            {
                return true;
            }
            auto const now = Time{1000U * round};
            auto const waiting = decide(start, poll(now)).state;
            if (waiting.alarm != start.alarm || !self(self, waiting, round + 1U))
            {
                return false;
            }
            for (auto const &event : {reply(now, now, 1850, round + 1U), reply(now, now, 500, 1U, 8U),
                                      reply(now, now - 1s, 0, round), reply(now + 800ms, now, 0, round),
                                      reply(now, now, 0, 1U), reply(now, now, 0, round + 1U)})
            {
                auto const next = decide(waiting, event).state;
                auto const &raw = event.reading;
                if (waiting.alarm && !next.alarm &&
                    (raw.poll != now || event.now >= now + 750ms || raw.level.value > 1500 ||
                     (waiting.last && waiting.last->session == raw.session && raw.sequence <= waiting.last->sequence)))
                {
                    return false;
                }
                if (!self(self, next, round + 1U))
                {
                    return false;
                }
            }
            return true;
        };
        REQUIRE(explore(explore, ALARM, 1U));
    }

    TEST_CASE("Replay starts at the state before the oldest retained event", "[telemetry]")
    {
        Recorder<2U> recorder;
        (void)recorder.apply(poll(0ms));
        (void)recorder.apply(HIGH);
        (void)recorder.apply(poll(1s));
        (void)recorder.apply(reply(1010ms, 1s, 1550, 2));
        REQUIRE(recorder.initial() == ALARM);
        REQUIRE_FALSE(recorder.compare(BASELINE));
        auto const diff = recorder.compare(SHADOW);
        REQUIRE(diff);
        CHECK(diff->original.index == 4U);
        CHECK(diff->candidate.reason == Reason::cleared);
        CHECK(recorder.current().alarm);
    }

    TEST_CASE("Bench input is strict and the trace includes the complete decision", "[telemetry]")
    {
        REQUIRE(bench::FrameReader{"S 10 0 7 1 1800"}.input() == HIGH);
        REQUIRE(bench::response("S 0 7 1 1800") == HIGH.reading);
        for (auto const *line : {"", "S 1 2 3", "S 1 2 3 4 ", "S -1 2 3 4", "S 1 4294967296 1 0", "S 1 2 3 4x"})
        {
            CHECK_FALSE(bench::response(line));
        }
        bench::Line line;
        CHECK(line.trace({2U, HIGH, {ALARM, Reason::raised}}) == "V1 2 S 10 0 7 1 1800 | raised fresh alarm 1800");
    }

    TEST_CASE("A full window refuses new samples and keeps the stored ones", "[telemetry]")
    {
        SampleWindow<int, 1U, 2U> window;
        constexpr std::array frame{42, 43};
        REQUIRE(window.append(frame));
        CHECK_FALSE(window.append(frame));
        CHECK(window.samples()[1] == 43);
#ifdef __cpp_lib_mdspan
        CHECK((window.matrix()[0, 1] == 43));
#endif
    }
} // namespace
