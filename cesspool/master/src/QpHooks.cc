// Callbacks that QP/C++ expects from the application: the clock tick and the assertion handler.
// Shared by the master and master_lab nodes.

#include <esp32/device/CrashRecord.hh>

#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include <esp_err.h>
#include <esp_timer.h>
#include <qpcpp.hpp>

namespace
{
    constexpr std::uint64_t QP_TICK_PERIOD_US = 1000U;

    [[maybe_unused]] std::uint8_t qfTickSender{};
    esp_timer_handle_t qfTickTimer{};

    void qfTickCallback(void *)
    {
        QP::QF::TICK_X(0U, &qfTickSender);
    }
} // namespace

namespace QP
{
    void QF::onStartup()
    {
        esp_timer_create_args_t timerArgs{};
        timerArgs.callback = &qfTickCallback;
        timerArgs.arg = nullptr;
        timerArgs.dispatch_method = ESP_TIMER_TASK;
        timerArgs.name = "qp_tick";

        ESP_ERROR_CHECK(esp_timer_create(&timerArgs, &qfTickTimer));
        ESP_ERROR_CHECK(esp_timer_start_periodic(qfTickTimer, QP_TICK_PERIOD_US));
    }

    void QF::onCleanup()
    {
        ESP_ERROR_CHECK(esp_timer_stop(qfTickTimer));
        ESP_ERROR_CHECK(esp_timer_delete(qfTickTimer));
        qfTickTimer = nullptr;
    }
} // namespace QP

extern "C" Q_NORETURN Q_onAssert(char_t const *const module, int_t location)
{
    esp32::device::recordAssertion(module, static_cast<std::int32_t>(location));

    // Panic path: raw stderr output intentionally kept outside normal telemetry sinks.
    std::fprintf(stderr, "\n!!! QP ASSERTION FAILED !!!\n");
    std::fprintf(stderr, "Module: %s\n", module != nullptr ? module : "<null>");
    std::fprintf(stderr, "Location: %d\n\n", location);
    std::fflush(stderr);
    abort();
}
