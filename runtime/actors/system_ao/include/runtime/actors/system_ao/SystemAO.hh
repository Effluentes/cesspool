#pragma once

#include <cstdint>
#include <type_traits>
#include <qpcpp.hpp>
#include <runtime/actors/common/Signals.hh>
#include <runtime/actors/common/ConfigurationSettingsEvt.hh>
#include <runtime/actors/common/interface/SystemRestart.hh>
#include <configuration/configuration/interface/ConfigurationStore.hh>

namespace runtime::actors
{
    enum class FaultSeverity : std::uint8_t
    {
        Warning,
        Critical
    };

    enum class FaultCode : std::uint32_t
    {
        Unknown = 0U,
        ProvisioningInvalidConfiguration = 0x1001U,
        ProvisioningAborted = 0x1002U,
        ConfigurationStorageFailure = 0x1003U
    };

    struct FaultRaisedEvt final : public QP::QEvt
    {
        FaultCode faultCode{FaultCode::Unknown};
        FaultSeverity severity{FaultSeverity::Warning};
        bool recoverable{false};
    };

    // Unia wyznaczająca maksymalny rozmiar bloku w puli zdarzeń QP (QF::poolInit).
    // Wszystkie składowe muszą być trywialnie destruowalne (POD).
    union LargestEvt
    {
        QP::QEvt base;
        FaultRaisedEvt faultRaised;
        ConfigurationSettingsEvt configurationSettings;

        LargestEvt() noexcept {}
        ~LargestEvt() noexcept = default;
    };

    static_assert(std::is_trivially_destructible_v<FaultRaisedEvt>,
                  "FaultRaisedEvt must be trivially destructible for QP event pool!");
    static_assert(std::is_trivially_destructible_v<ConfigurationSettingsEvt>,
                  "ConfigurationSettingsEvt must be trivially destructible for QP event pool!");
    static_assert(std::is_trivially_destructible_v<LargestEvt>,
                  "LargestEvt must be trivially destructible for QP event pool!");

    class SystemAO final : public QP::QActive
    {
    public:
        SystemAO(
            QP::QActive &provisioningAO,
            configuration::interface::ConfigurationStore &configStore,
            common::interface::SystemRestart &systemRestart) noexcept;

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

        enum class ConfigLoadResult
        {
            activated,
            unavailable,
            storageError
        };

        void raiseCriticalFault(FaultCode code, bool recoverable) noexcept;
        void notifyDisplayConfigReady() noexcept;
        ConfigLoadResult tryLoadAndActivateConfig(
            const char *successMsg,
            const char *failureMsg) noexcept;

        QP::QActive &provisioningAO_;
        configuration::interface::ConfigurationStore &configStore_;
        common::interface::SystemRestart &systemRestart_;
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