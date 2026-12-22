#include <runtime/composite_root/app/App.hh>
#include <runtime/composite_root/system_orchestrator/SystemOrchestrator.hh>
#include <cstdio>
#include <esp32/configuration/configuration/ConfigurationStore/ConfigurationStore.hh>
#include <esp32/human_machine_interface/display/Display.hh>
#include <qpcpp.hpp>
#include <esp_err.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <cstdint>

namespace
{
    constexpr std::uint64_t QP_TICK_PERIOD_US = 1000U;

    class Esp32SystemRestart final : public runtime::actors::common::interface::SystemRestart
    {
    public:
        void restart() noexcept override
        {
            esp_restart();
        }
    };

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
    fprintf(stderr, "\n!!! QP ASSERTION FAILED !!!\n");
    fprintf(stderr, "Module: %s\n", module);
    fprintf(stderr, "Location: %d\n\n", location);
    fflush(stderr);
    abort();
}

extern "C" void app_main()
{
    printf("Starting Cesspool application...\n");
    static esp32::configuration::ConfigurationStore esp32ConfigurationStore;
    static configuration::interface::ConfigurationStore &configurationStore = esp32ConfigurationStore;
    static esp32::human_machine_interface::Display esp32Display;
    static human_machine_interface::interface::Display &display = esp32Display;
    static Esp32SystemRestart systemRestart;
    static runtime::composite_root::SystemOrchestrator orchestrator(
        configurationStore,
        display,
        systemRestart);
    static runtime::composite_root::App app(orchestrator);
    app.run();
}