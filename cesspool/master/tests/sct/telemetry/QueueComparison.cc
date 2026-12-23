#include <foundation/core/SpscQueue.hh>
#include <runtime/composite_root/telemetry_app/TelemetryApp.hh>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <optional>
#include <span>

namespace
{
    using namespace monitoring::level;
    using Clock = std::chrono::steady_clock;

    struct Sink final : public interface::TelemetryPort
    {
        std::chrono::microseconds clockUs() const noexcept override { return {}; }
        void emit(Step const &, std::chrono::microseconds) noexcept override {}
    };

    // Compare queue handoff only: no domain decision, task switch or physical I/O on either side.
    template <typename Push, typename Pop>
    void measure(char const *name, Push push, Pop pop, std::size_t burst)
    {
        constexpr std::size_t RUNS = 1024U;
        std::array<Clock::time_point, 16U> sent{};
        std::array<std::int64_t, RUNS * 16U> latency{};
        std::size_t size{};
        std::size_t dropped{};
        for (std::size_t run = 0U; run < RUNS; ++run)
        {
            for (std::size_t i = 0U; i < burst; ++i)
            {
                Reading const reading{{}, 1U, static_cast<std::uint32_t>(i + 1U), {1550}};
                sent[i] = Clock::now();
                if (!push(reading))
                {
                    ++dropped;
                }
            }
            while (auto const item = pop())
            {
                auto const elapsed = Clock::now() - sent.at(item->sequence - 1U);
                latency.at(size++) = std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count();
            }
        }
        std::ranges::sort(std::span{latency}.first(size));
        std::cout << name << " burst=" << burst << " delivered=" << size << " dropped=" << dropped;
        if (size != 0U)
        {
            std::cout << " p99_ns=" << latency[(99U * size - 1U) / 100U];
        }
        std::cout << '\n';
    }
} // namespace

int main()
{
    Sink sink;
    runtime::composite_root::TelemetryApp app{sink};
    app.run();
    QP::QActive &actor = app.actor();
    foundation::SpscQueue<Reading, 8U> queue;
    std::cout << "SPSC bytes=" << sizeof(queue) << " QP medium block bytes=" << sizeof(runtime::actors::LargestEvt)
              << " QP queue storage bytes=" << 8U * sizeof(QP::QEvt const *) << '\n';
    for (auto burst : {1U, 8U, 16U})
    {
        measure("SPSC", [&](Reading reading) { return queue.push(reading); },
                [&] { return queue.pop(); }, burst);
        measure("QP", [&](Reading reading) { return app.actor().submit(reading); },
                [&]() -> std::optional<Reading>
                {
                    auto const *event = actor.m_eQueue.get(0U);
                    if (event == nullptr)
                    {
                        return std::nullopt;
                    }
                    auto reading = static_cast<runtime::actors::LevelReadingEvt const *>(event)->reading;
                    QP::QF::gc(event);
                    return reading;
                }, burst);
    }
}
