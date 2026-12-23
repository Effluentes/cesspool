#pragma once

#include <cstdint>
#include <qpcpp.hpp>
#include <observability/logs/Logger.hh>
#include <observability/logs/Scopes.hh>
#include <runtime/actors/common/Events.hh>
#include <runtime/actors/common/Signals.hh>
#include <runtime/actors/common/interface/SystemRestart.hh>
#include <configuration/configuration/interface/ConfigurationStore.hh>
#include <connectivity/provisioning/interface/EntropySource.hh>

namespace runtime::actors
{
    class SystemAO final : public QP::QActive
    {
    public:
        SystemAO(
            QP::QActive &provisioningAO,
            QP::QActive &networkAO,
            configuration::interface::ConfigurationStore &configStore,
            common::interface::SystemRestart &systemRestart,
            connectivity::interface::EntropySource &entropy,
            observability::logs::LogEmitter logEmitter = {}) noexcept;

        SystemAO(SystemAO const &) = delete;
        SystemAO &operator=(SystemAO const &) = delete;
        SystemAO(SystemAO &&) = delete;
        SystemAO &operator=(SystemAO &&) = delete;

    private:
        Q_STATE_DECL(initial);
        Q_STATE_DECL(alive);
        Q_STATE_DECL(initializing);
        Q_STATE_DECL(readingConfig);
        Q_STATE_DECL(firstConfiguration);
        Q_STATE_DECL(operational);
        Q_STATE_DECL(faulted);
        Q_STATE_DECL(rebooting);

        enum class ConfigLoadResult : std::uint8_t
        {
            activated,
            unavailable,
            storageError
        };

        void raiseCriticalFault(FaultCode code, bool recoverable) noexcept;
        void notifyDisplayConfigReady() noexcept;
        void requestNetworkConnection() noexcept;
        void commitProvisionedNetwork(ProvisionedNetworkEvt const &network) noexcept;
        [[nodiscard]] configuration::DeviceCredential generateDeviceCredential() noexcept;
        void ensureDeviceCredential() noexcept;
        void announceServer() noexcept;
        [[nodiscard]] ConfigLoadResult tryLoadAndActivateConfig() noexcept;

        QP::QActive &provisioningAO_;
        QP::QActive &networkAO_;
        configuration::interface::ConfigurationStore &configStore_;
        common::interface::SystemRestart &systemRestart_;
        connectivity::interface::EntropySource &entropy_;
        observability::logs::Logger logger_;
        QP::QTimeEvt retryTimer_;
        QP::QTimeEvt operationalStableTimer_;
        QP::QTimeEvt configLoadTimer_;

        configuration::Configuration activeConfiguration_{};
        FaultCode faultCode_{FaultCode::Unknown};
        std::uint8_t retryAttempts_{0U};
        bool hasConfiguration_{false};
        bool faultRecoverable_{false};
        bool warningFaultActive_{false};

        static constexpr std::uint8_t maxRecoveryAttempts_{3U};
    };

} // namespace runtime::actors
