#pragma once

#include <configuration/settings/interface/ConfigurationStore.hh>
#include <device/restart/interface/SystemRestart.hh>
#include <observability/logs/Logger.hh>
#include <observability/logs/Scopes.hh>
#include <runtime/actors/messaging/Events.hh>
#include <runtime/actors/messaging/ProgressSignal.hh>
#include <runtime/actors/messaging/Signals.hh>
#include <security/entropy/interface/EntropySource.hh>

#include <cstdint>

#include <qpcpp.hpp>

namespace runtime::actors
{
    class SystemAO final : public QP::QActive
    {
    public:
        SystemAO(
            QP::QActive &provisioningAO,
            QP::QActive &networkAO,
            configuration::settings::interface::ConfigurationStore &configStore,
            device::restart::interface::SystemRestart &systemRestart,
            security::entropy::interface::EntropySource &entropy,
            observability::logs::LogEmitter logEmitter = {}) noexcept;

        SystemAO(SystemAO const &) = delete;
        SystemAO &operator=(SystemAO const &) = delete;
        SystemAO(SystemAO &&) = delete;
        SystemAO &operator=(SystemAO &&) = delete;

        void startProgress(ProgressSignal::Callback callback) noexcept { progress_.start(callback); }

    private:
        Q_STATE_DECL(initial);
        Q_STATE_DECL(supervised);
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
        void publishPreferences() noexcept;
        void requestNetworkConnection() noexcept;
        void commitProvisionedNetwork(ProvisionedNetworkEvt const &network) noexcept;
        void ensureDeviceCredential() noexcept;
        void announceServer() noexcept;
        [[nodiscard]] ConfigLoadResult tryLoadAndActivateConfig() noexcept;

        QP::QActive &provisioningAO_;
        QP::QActive &networkAO_;
        configuration::settings::interface::ConfigurationStore &configStore_;
        device::restart::interface::SystemRestart &systemRestart_;
        security::entropy::interface::EntropySource &entropy_;
        observability::logs::Logger logger_;
        QP::QTimeEvt retryTimer_;
        QP::QTimeEvt operationalStableTimer_;
        QP::QTimeEvt configLoadTimer_;
        ProgressSignal progress_{*this};

        configuration::settings::Configuration activeConfiguration_{};
        FaultCode faultCode_{FaultCode::unknown};
        std::uint8_t retryAttempts_{0U};
        bool faultRecoverable_{false};
    };

} // namespace runtime::actors
