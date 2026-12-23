#include <runtime/application/system_orchestrator/SystemOrchestrator.hh>

namespace runtime::application
{
    SystemOrchestrator::SystemOrchestrator(
        configuration::settings::interface::ConfigurationStore &configurationStore,
        human_machine_interface::display::interface::Display &display,
        human_machine_interface::input::interface::InputDevice &input,
        device::restart::interface::SystemRestart &systemRestart,
        ConnectivityPorts const &connectivity,
        observability::logs::LogEmitter logEmitter)
        : display_(display),
          input_(input),
          wifiAO_(connectivity.wifi, connectivity.entropy, logEmitter),
          provisioningAO_(
              wifiAO_.ao, connectivity.provisioningTransport, connectivity.entropy, logEmitter),
          cloudSyncAO_(
              connectivity.https,
              connectivity.codec,
              connectivity.entropy,
              connectivity.deviceId,
              connectivity.defaultServerUrl,
              logEmitter,
              connectivity.logSource),
          systemAO_(
              provisioningAO_.ao,
              wifiAO_.ao,
              configurationStore,
              systemRestart,
              connectivity.entropy,
              logEmitter),
          displayAO_(display, input, logEmitter)
    {
    }

    std::expected<void, SystemOrchestratorErrorStatus> SystemOrchestrator::orchestrate()
    {
        if (!display_.init().has_value())
        {
            return std::unexpected(SystemOrchestratorErrorStatus::displayStartFailed);
        }

        // SystemAO starts last: it drives the others as soon as it runs.
        displayAO_.start();
        cloudSyncAO_.start();
        wifiAO_.start();
        provisioningAO_.start();
        systemAO_.start();

        // Last, because events may arrive at once. The device works without its buttons, so a
        // failure is only reported.
        if (!input_.start().has_value())
        {
            return std::unexpected(SystemOrchestratorErrorStatus::inputStartFailed);
        }
        return {};
    }

    void SystemOrchestrator::startProgress(ProgressCallbacks const &callbacks) noexcept
    {
        displayAO_.ao.startProgress(callbacks.display);
        cloudSyncAO_.ao.startProgress(callbacks.cloudSync);
        wifiAO_.ao.startProgress(callbacks.wifi);
        provisioningAO_.ao.startProgress(callbacks.provisioning);
        systemAO_.ao.startProgress(callbacks.system);
    }
} // namespace runtime::application
