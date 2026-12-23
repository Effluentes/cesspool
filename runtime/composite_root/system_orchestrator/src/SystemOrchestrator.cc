#include "runtime/composite_root/system_orchestrator/SystemOrchestrator.hh"

namespace runtime::composite_root
{
    SystemOrchestrator::SystemOrchestrator(
        configuration::interface::ConfigurationStore &configurationStore,
        human_machine_interface::interface::Display &display,
        actors::common::interface::SystemRestart &systemRestart,
        observability::logs::LogEmitter logEmitter)
        : display_(display),
          provisioningAO_(logEmitter),
          systemAO_(provisioningAO_.ao, configurationStore, systemRestart, logEmitter),
          displayAO_(display, logEmitter)
    {
    }

    std::expected<void, SystemOrchestratorErrorStatus> SystemOrchestrator::orchestrate()
    {
        if (!display_.init().has_value())
        {
            return std::unexpected(SystemOrchestratorErrorStatus::DisplayStartFailed);
        }

        displayAO_.start();
        provisioningAO_.start();
        systemAO_.start();

        return {};
    }
} // namespace runtime::composite_root
