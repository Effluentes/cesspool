#include "runtime/composite_root/system_orchestrator/SystemOrchestrator.hh"

namespace runtime::composite_root
{
    SystemOrchestrator::SystemOrchestrator(
        configuration::interface::ConfigurationStore &configurationStore,
        human_machine_interface::interface::Display &display,
        actors::common::interface::SystemRestart &systemRestart,
        ConnectivityPorts const &connectivity,
        observability::logs::LogEmitter logEmitter)
        : display_(display),
          wifiAO_(connectivity.wifi, connectivity.entropy, logEmitter),
          provisioningAO_(
              wifiAO_.ao, connectivity.provisioningTransport, connectivity.entropy, logEmitter),
          cloudSyncAO_(
              connectivity.https,
              connectivity.codec,
              connectivity.entropy,
              connectivity.deviceId,
              connectivity.defaultServerUrl,
              logEmitter),
          systemAO_(
              provisioningAO_.ao,
              wifiAO_.ao,
              configurationStore,
              systemRestart,
              connectivity.entropy,
              logEmitter),
          displayAO_(display, logEmitter)
    {
    }

    std::expected<void, SystemOrchestratorErrorStatus> SystemOrchestrator::orchestrate()
    {
        if (!display_.init().has_value())
        {
            return std::unexpected(SystemOrchestratorErrorStatus::DisplayStartFailed);
        }

        // SystemAO starts last: it drives the others as soon as it runs.
        displayAO_.start();
        cloudSyncAO_.start();
        wifiAO_.start();
        provisioningAO_.start();
        systemAO_.start();

        return {};
    }
} // namespace runtime::composite_root
