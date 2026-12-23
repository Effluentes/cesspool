#include <catch2/catch_test_macros.hpp>

#include <monitoring/bench/BenchText.hh>
#include <runtime/application/telemetry_app/TelemetryApp.hh>
#include <sct/VirtualClock.hh>

#include <array>
#include <string_view>

namespace
{
    using namespace monitoring::level;
    namespace bench = monitoring::bench;
    using namespace std::chrono_literals;

    class World final : public interface::TelemetryPort
    {
    public:
        World() { app.run(); }
        [[nodiscard]] std::chrono::microseconds clockUs() const noexcept override { return clock.now(); }

        void emit(Step const &step, std::chrono::microseconds) noexcept override
        {
            if (count < steps.size())
            {
                steps[count] = step;
            }
            ++count;
        }

        void reply(Time at, std::string_view line)
        {
            clock.schedule(at, [this, line]
            {
                auto const sample = bench::response(line);
                REQUIRE(sample);
                REQUIRE(app.actor().submit(*sample));
            });
        }

        void runUntil(Time end)
        {
            while (now() < end)
            {
                clock.advanceOneMillisecond();
                drain();
                QP::QF::tickX_(0U);
                drain();
            }
        }

        sct::VirtualClock clock{};
        runtime::application::TelemetryApp app{*this};
        std::array<Step, 10U> steps{};
        std::size_t count{};

    private:
        void drain()
        {
            QP::QActive &actor = app.actor();
            while (auto const *event = actor.m_eQueue.get(0U))
            {
                actor.dispatch(event, 0U);
                QP::QF::gc(event);
            }
        }
    };

    TEST_CASE("Telemetry master retains the alarm through loss, delay and a sensor restart", "[telemetry]")
    {
        World world;
        world.reply(1010ms, "S 1000 7 42 1850");
        world.reply(4010ms, "S 2000 7 43 0");
        world.reply(4020ms, "S 4000 8 1 1550");
        world.reply(4030ms, "S 4000 8 1 1550");
        world.reply(5010ms, "S 5000 8 2 500");
        world.runUntil(5010ms);
        REQUIRE(world.count == world.steps.size());
        REQUIRE(world.app.actor().incident());
        CHECK(world.app.actor().incident()->current().alarm);
        CHECK(world.app.actor().incident()->current().quality == Quality::stale);
        CHECK(world.steps[5].decision.reason == Reason::unmatchedPoll);
        CHECK(world.steps[6].decision.state.alarm);
        CHECK(world.steps[7].decision.reason == Reason::outOfOrder);
        CHECK(world.steps.back().decision.reason == Reason::cleared);

        for (unsigned run = 0U; run < 100U; ++run)
        {
            Recorder<16U> replay;
            for (auto const &step : world.steps)
            {
                REQUIRE(replay.apply(step.input) == step);
            }
            auto const diff = replay.compare(SHADOW);
            REQUIRE(diff);
            CHECK(diff->original.index == 7U);
        }
    }
} // namespace
