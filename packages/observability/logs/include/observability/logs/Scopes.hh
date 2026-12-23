#pragma once

#include <observability/logs/Logger.hh>

namespace observability::logs::scopes
{
    inline constexpr ModuleScope BOOT{"Boot", 1U};
    inline constexpr ModuleScope APP{"App", 2U};
    inline constexpr ModuleScope SYSTEM_ORCHESTRATOR{"SystemOrchestrator", 3U};
    inline constexpr ModuleScope SYSTEM_AO{"SystemAO", 4U};
    inline constexpr ModuleScope DISPLAY_AO{"DisplayAO", 5U};
    inline constexpr ModuleScope PROVISIONING_AO{"ProvisioningAO", 6U};
    inline constexpr ModuleScope WIFI_AO{"WiFiAO", 7U};
    inline constexpr ModuleScope CONFIGURATION_STORE{"ConfigurationStore", 8U};
    inline constexpr ModuleScope CLOUD_SYNC_AO{"CloudSyncAO", 9U};
    inline constexpr ModuleScope BLE_PROVISIONING{"BleProvisioning", 10U};
    inline constexpr ModuleScope WIFI_STATION{"WiFiStation", 11U};
    inline constexpr ModuleScope HTTPS_CLIENT{"HttpsClient", 12U};
    inline constexpr ModuleScope SIMULATED_PROVISIONING{"SimulatedProvisioning", 13U};
    inline constexpr ModuleScope BENCH{"Bench", 14U};
} // namespace observability::logs::scopes
