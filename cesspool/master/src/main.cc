#include <esp32/configuration/configuration/ConfigurationStore/ConfigurationStore.hh>
#include <esp32/human_machine_interface/display/Display.hh>
#include <observability/Esp32Logger.hh>
#include <observability/logs/Logger.hh>
#include <observability/logs/Scopes.hh>
#include <runtime/composite_root/app/App.hh>
#include <runtime/composite_root/system_orchestrator/SystemOrchestrator.hh>

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <esp_attr.h>
#include <esp_err.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <qpcpp.hpp>

namespace
{
    constexpr std::uint64_t QP_TICK_PERIOD_US = 1000U;
    constexpr std::uint32_t CRASH_BREADCRUMB_MAGIC = 0x51504352U; // "QPCR"

    struct CrashBreadcrumb
    {
        std::uint32_t magic;
        std::uint32_t assertCount;
        std::int32_t lastLocation;
        std::array<char, 32U> lastModule;
    };

    RTC_NOINIT_ATTR CrashBreadcrumb g_crashBreadcrumb;

    void initAndReportCrashBreadcrumb(observability::logs::Logger const &logger) noexcept
    {
        const auto resetReason = esp_reset_reason();
        logger.info("Boot reset reason={}", static_cast<std::int32_t>(resetReason));

        if (resetReason == ESP_RST_POWERON || g_crashBreadcrumb.magic != CRASH_BREADCRUMB_MAGIC)
        {
            g_crashBreadcrumb.magic = CRASH_BREADCRUMB_MAGIC;
            g_crashBreadcrumb.assertCount = 0U;
            g_crashBreadcrumb.lastLocation = 0;
            g_crashBreadcrumb.lastModule.fill('\0');
            return;
        }

        if (g_crashBreadcrumb.assertCount > 0U)
        {
            g_crashBreadcrumb.lastModule.back() = '\0';
            logger.error(
                "Previous QP assert detected (count={}, loc={})",
                g_crashBreadcrumb.assertCount,
                g_crashBreadcrumb.lastLocation);
        }
    }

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
    if (g_crashBreadcrumb.magic != CRASH_BREADCRUMB_MAGIC)
    {
        g_crashBreadcrumb.magic = CRASH_BREADCRUMB_MAGIC;
        g_crashBreadcrumb.assertCount = 0U;
    }
    ++g_crashBreadcrumb.assertCount;
    g_crashBreadcrumb.lastLocation = static_cast<std::int32_t>(location);
    g_crashBreadcrumb.lastModule.fill('\0');
    if (module != nullptr)
    {
        std::strncpy(
            g_crashBreadcrumb.lastModule.data(),
            module,
            g_crashBreadcrumb.lastModule.size() - 1U);
    }

    // Panic path: raw stderr output intentionally kept outside normal telemetry sinks.
    std::fprintf(stderr, "\n!!! QP ASSERTION FAILED !!!\n");
    std::fprintf(stderr, "Module: %s\n", module != nullptr ? module : "<null>");
    std::fprintf(stderr, "Location: %d\n\n", location);
    std::fflush(stderr);
    abort();
}

extern "C" void app_main()
{
    static esp32::observability::Esp32MonotonicClock monotonicClock;
    static esp32::observability::Esp32ConsoleSink consoleSink(monotonicClock);
    const auto logEmitter = consoleSink.emitter();

    const observability::logs::Logger bootLogger(observability::logs::scopes::BOOT, logEmitter);
    bootLogger.info("Starting Cesspool application");
    initAndReportCrashBreadcrumb(bootLogger);

    static esp32::configuration::ConfigurationStore esp32ConfigurationStore(logEmitter);
    static configuration::interface::ConfigurationStore &configurationStore = esp32ConfigurationStore;
    static esp32::human_machine_interface::Display esp32Display;
    static human_machine_interface::interface::Display &display = esp32Display;
    static Esp32SystemRestart systemRestart;
    static runtime::composite_root::SystemOrchestrator orchestrator(
        configurationStore,
        display,
        systemRestart,
        logEmitter);
    static runtime::composite_root::App app(orchestrator, logEmitter);
    app.run();
}
