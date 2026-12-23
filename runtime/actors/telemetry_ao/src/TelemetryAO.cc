#include <runtime/actors/telemetry_ao/TelemetryAO.hh>

#include <runtime/actors/messaging/TimeTicks.hh>

namespace runtime::actors
{
    namespace
    {
        using namespace monitoring::level;

        constexpr auto PERIOD = toQpTicks(std::chrono::seconds{1});
    }

    TelemetryAO::TelemetryAO(monitoring::level::interface::TelemetryPort &port) noexcept
        : QP::QActive(Q_STATE_CAST(&TelemetryAO::initial)),
          port_(port),
          poll_(this, std::to_underlying(Signals::LEVEL_POLL_SIG), 0U)
    {
    }

    bool TelemetryAO::submit(monitoring::level::Reading reading) noexcept
    {
        // Reserve a slot for the single outstanding timer.
        auto const received = port_.clockUs();
        return bus::tryPost<Signals::LEVEL_READING_SIG>(
            *this, nullptr, 1U, [reading, received](LevelReadingEvt &evt) noexcept
            {
                evt.reading = reading;
                evt.received = received;
            });
    }

    void TelemetryAO::record(monitoring::level::Input input, std::chrono::microseconds received) noexcept
    {
        auto const &step = history_.apply(input);
        if (!incident_ && step.decision.state.alarm && step.decision.state.quality == Quality::stale)
        {
            incident_.emplace(history_);
        }
        const auto latency =
            input.kind == Kind::sample ? port_.clockUs() - received : std::chrono::microseconds{};
        port_.emit(step, latency);
    }

    Q_STATE_DEF(TelemetryAO, initial)
    {
        (void)e;
        return tran(&TelemetryAO::active);
    }

    Q_STATE_DEF(TelemetryAO, active)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
            poll_.armX(PERIOD, 0U);
            return Q_HANDLED();
        case Q_EXIT_SIG:
            (void)poll_.disarm();
            return Q_HANDLED();
        case Signals::LEVEL_POLL_SIG:
            record({Kind::poll, port_.now()});
            (void)poll_.rearm(PERIOD);
            return Q_HANDLED();
        case Signals::LEVEL_READING_SIG:
        {
            auto const &sample = *Q_EVT_CAST(LevelReadingEvt);
            record({Kind::sample, port_.now(), sample.reading}, sample.received);
            return Q_HANDLED();
        }
        default:
            return super(&QP::QHsm::top);
        }
    }
} // namespace runtime::actors
