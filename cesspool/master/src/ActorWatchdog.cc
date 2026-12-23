#include <master/ActorWatchdog.hh>

#include <esp32/device/ProgressWatchdog.hh>

#include <sdkconfig.h>

#if !defined(CONFIG_ESP_TASK_WDT_EN) || !defined(CONFIG_ESP_TASK_WDT_INIT)
#error "CESSPOOL_ACTOR_WATCHDOG needs the ESP-IDF task watchdog, initialized at startup"
#endif

namespace master
{
    namespace
    {
        esp32::device::ProgressWatchdog display;
        esp32::device::ProgressWatchdog cloudSync;
        esp32::device::ProgressWatchdog wifi;
        esp32::device::ProgressWatchdog provisioning;
        esp32::device::ProgressWatchdog system;
    } // namespace

    runtime::composite_root::SystemOrchestrator::ProgressCallbacks startActorWatchdog() noexcept
    {
        display.start("DisplayAO");
        cloudSync.start("CloudSyncAO");
        wifi.start("WiFiAO");
        provisioning.start("ProvisioningAO");
        system.start("SystemAO");

        return {
            .display = []() noexcept { display.report(); },
            .cloudSync = []() noexcept { cloudSync.report(); },
            .wifi = []() noexcept { wifi.report(); },
            .provisioning = []() noexcept { provisioning.report(); },
            .system = []() noexcept { system.report(); }};
    }
} // namespace master
