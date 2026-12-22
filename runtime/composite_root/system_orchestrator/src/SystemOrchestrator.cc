#include "runtime/composite_root/system_orchestrator/SystemOrchestrator.hh"

namespace runtime::composite_root
{
    namespace
    {
        constexpr char logTag[] = "SystemOrchestrator";
    }

    SystemOrchestrator::SystemOrchestrator(
        configuration::interface::ConfigurationStore &configurationStore,
        human_machine_interface::interface::Display &display,
        actors::common::interface::SystemRestart &systemRestart)
        : provisioningAO_(),
          systemAO_(provisioningAO_.ao, configurationStore, systemRestart),
          displayAO_(display, configurationStore)
    {
    }

    [[nodiscard]] std::expected<void, SystemOrchestratorErrorStatus>
    SystemOrchestrator::orchestrate()
    {
        displayAO_.start();
        provisioningAO_.start();
        systemAO_.start();

        return {};
    }
}