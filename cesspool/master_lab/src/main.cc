#include <esp32/connectivity/BenchUart.hh>
#include <esp32/observability/ConsoleSink.hh>
#include <foundation/core/LibraryFeatures.hh>
#include <foundation/core/SpscQueue.hh>
#include <monitoring/bench/BenchText.hh>
#include <monitoring/level/interface/TelemetryPort.hh>
#include <observability/logs/Logger.hh>
#include <observability/logs/Scopes.hh>
#include <runtime/application/telemetry_app/TelemetryApp.hh>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>

#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

namespace
{
    using namespace monitoring::level;
    namespace bench = monitoring::bench;

    struct Delivery
    {
        Step step{};
        std::chrono::microseconds latency{};
    };

    class BenchPort final : public interface::TelemetryPort
    {
    public:
        [[nodiscard]] std::chrono::microseconds clockUs() const noexcept override
        {
            return std::chrono::microseconds{esp_timer_get_time()};
        }

        // The actor never waits for UART or the console.
        void emit(Step const &step, std::chrono::microseconds latency) noexcept override
        {
            if (!pending.push({step, latency}))
            {
                drops.fetch_add(1U, std::memory_order_relaxed);
            }
        }

        foundation::core::SpscQueue<Delivery, 8U> pending{};
        std::atomic<std::uint32_t> drops{};
    };
} // namespace

extern "C" void app_main()
{
    static esp32::observability::MonotonicClock clock;
    static esp32::observability::ConsoleSink sink{clock};
    observability::logs::Logger const logger{
        observability::logs::scopes::BENCH, observability::logs::LogEmitter::bind(sink)};
    auto const &features = foundation::core::LIBRARY_FEATURES;
    logger.info("expected={} mdspan={} inplace_vector={}",
                features.expected, features.mdspan, features.inplaceVector);
    logger.info("start_lifetime_as={} reflection={}", features.startLifetime, features.reflection);
    static esp32::connectivity::BenchUart uart;
    if (!uart.init())
    {
        logger.error("Bench UART initialization failed");
        return;
    }
    static BenchPort port;
    static runtime::application::TelemetryApp app{port};
    app.run();

    bench::Line line;
    std::uint32_t sent{};
    std::uint32_t rejected{};
    std::uint32_t accepted{};
    while (true)
    {
        if (auto const delivery = port.pending.pop())
        {
            auto const &step = delivery->step;
            if (step.input.kind == Kind::poll)
            {
                if (uart.send(line.poll(step.input.now)))
                {
                    ++sent;
                }
                else
                {
                    logger.warn("Poll transmission failed");
                }
                if (sent % 60U == 0U)
                {
                    logger.info("polls={} accepted={} rejected={} outputDrops={}",
                                sent, accepted, rejected, port.drops.load(std::memory_order_relaxed));
                }
            }
            else
            {
                logger.info("delivery={} latencyUs={}", static_cast<std::uint32_t>(step.index),
                            static_cast<std::uint32_t>(delivery->latency.count()));
                auto const reason = step.decision.reason;
                if (reason == Reason::raised || reason == Reason::held || reason == Reason::cleared)
                {
                    ++accepted;
                }
                else
                {
                    ++rejected;
                }
            }
            // Machine-readable replay stream, separate from diagnostic log records.
            auto const text = line.trace(step);
            (void)std::fwrite(text.data(), 1U, text.size(), stdout);
            (void)std::fputc('\n', stdout);
        }
        if (auto const bytes = uart.receive())
        {
            auto const response = bench::response(*bytes);
            if (!response || !app.actor().submit(*response))
            {
                ++rejected;
            }
        }
        vTaskDelay(1U);
    }
}
