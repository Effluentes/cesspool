#include "runtime/composite_root/system_orchestrator/SystemOrchestrator.hh"

namespace runtime::composite_root
{
    namespace
    {
        constexpr char logTag[] = "SystemOrchestrator";
    }

    SystemOrchestrator::SystemOrchestrator(
        configuration::interface::ConfigurationStore &configurationStore,
        human_machine_interface::interface::Display &display)
        : provisioningAO_(),
          systemAO_(provisioningAO_.ao, configurationStore),
          displayAO_(display, configurationStore)
    {
    }

    [[nodiscard]] std::expected<void, SystemOrchestratorErrorStatus>
    SystemOrchestrator::orchestrate()
    {
        displayAO_.start();
        provisioningAO_.start();
        systemAO_.start();

        auto *const loadReqEvt = Q_NEW(QP::QEvt, static_cast<QP::QSignal>(runtime::actors::Signals::CONFIG_LOAD_REQ_SIG));
        systemAO_.post(*loadReqEvt);

        return {};
    }
}