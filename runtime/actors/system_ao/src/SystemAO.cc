#include "runtime/actors/system_ao/SystemAO.hh"
#include <cstdio>

namespace runtime::actors
{
    namespace
    {
        constexpr QP::QTimeEvtCtr CONFIG_LOAD_DELAY_TICKS = 1U;
        constexpr QP::QTimeEvtCtr RETRY_DELAY_TICKS = 2000U;
        constexpr QP::QTimeEvtCtr REBOOT_GRACE_TICKS = 200U;
        constexpr QP::QTimeEvtCtr OPERATIONAL_STABLE_TICKS = 10000U;

        constexpr unsigned long toHexCode(FaultCode code) noexcept
        {
            return static_cast<unsigned long>(code);
        }
    } // namespace

    SystemAO::SystemAO(
        QP::QActive &provisioningAO,
        configuration::interface::ConfigurationStore &configStore,
        common::interface::SystemRestart &systemRestart) noexcept
        : QP::QActive(Q_STATE_CAST(&SystemAO::initial)),
          provisioningAO_(provisioningAO),
          configStore_(configStore),
          systemRestart_(systemRestart),
          retryTimer_(this, static_cast<QP::QSignal>(Signals::RETRY_TIMEOUT_SIG), 0U),
          operationalStableTimer_(
              this,
              static_cast<QP::QSignal>(Signals::OPERATIONAL_STABLE_SIG),
              0U),
          configLoadTimer_(this, static_cast<QP::QSignal>(Signals::CONFIG_LOAD_REQ_SIG), 0U)
    {
    }

    void SystemAO::raiseCriticalFault(FaultCode code, bool recoverable) noexcept
    {
        auto *const displayErrorEvt =
            Q_NEW(QP::QEvt, static_cast<QP::QSignal>(Signals::DISPLAY_SHOW_ERROR_SIG));
        QP::QF::PUBLISH(displayErrorEvt, this);

        auto *fault = Q_NEW(FaultRaisedEvt, static_cast<QP::QSignal>(Signals::FAULT_RAISED_SIG));
        fault->faultCode = code;
        fault->severity = FaultSeverity::Critical;
        fault->recoverable = recoverable;
        POST(fault, this);
    }

    void SystemAO::notifyDisplayConfigReady() noexcept
    {
        auto *const evt =
            Q_NEW(ConfigurationSettingsEvt, static_cast<QP::QSignal>(Signals::CONFIG_LOADED_SIG));
        evt->language = activeConfiguration_.language;
        evt->screensaverScreen = activeConfiguration_.screensaverScreen;
        evt->homeScreen = activeConfiguration_.homeScreen;
        QP::QF::PUBLISH(evt, this);
    }

    SystemAO::ConfigLoadResult SystemAO::tryLoadAndActivateConfig(
        const char *successMsg,
        const char *failureMsg) noexcept
    {
        const auto configuration = configStore_.readConfiguration();
        if (!configuration.has_value())
        {
            if (configuration.error() == configuration::interface::ConfigReaderError::STORAGE_ERROR)
            {
                std::printf("[SystemAO] Configuration storage read failed\n");
                return ConfigLoadResult::storageError;
            }
            if (failureMsg != nullptr)
            {
                std::printf("%s\n", failureMsg);
            }
            return ConfigLoadResult::unavailable;
        }

        if (configuration->wifi.ssid.empty())
        {
            if (failureMsg != nullptr)
            {
                std::printf("%s\n", failureMsg);
            }
            return ConfigLoadResult::unavailable;
        }

        activeConfiguration_ = configuration.value();
        hasConfiguration_ = true;
        if (successMsg != nullptr)
        {
            std::printf("%s\n", successMsg);
        }
        notifyDisplayConfigReady();
        return ConfigLoadResult::activated;
    }

    Q_STATE_DEF(SystemAO, initial)
    {
        (void)e;
        std::printf("[SystemAO] Initializing SystemAO\n");
        subscribe(static_cast<QP::QSignal>(Signals::CONFIG_CHANGED_SIG));
        return tran(&alive);
    }

    Q_STATE_DEF(SystemAO, alive)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            std::printf("[SystemAO] State: ALIVE\n");
            return Q_HANDLED();
        }

        case Q_INIT_SIG:
        {
            return tran(&initializing);
        }

        case Signals::FAULT_RAISED_SIG:
        {
            auto const &fault = *Q_EVT_CAST(FaultRaisedEvt);
            faultCode_ = fault.faultCode;

            if (fault.severity == FaultSeverity::Warning)
            {
                warningFaultActive_ = true;
                std::printf("[SystemAO] Warning fault raised (code=0x%04lX)\n", toHexCode(faultCode_));
                return Q_HANDLED();
            }

            faultRecoverable_ = fault.recoverable;
            std::printf("[SystemAO] Critical fault raised (code=0x%04lX, recoverable=%d)\n",
                        toHexCode(faultCode_), faultRecoverable_);
            return tran(&faulted);
        }

        case Signals::SYSTEM_RESET_REQ_SIG:
        {
            return tran(&rebooting);
        }

        default:
        {
            return super(&QP::QHsm::top);
        }
        }
    }

    Q_STATE_DEF(SystemAO, initializing)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            std::printf("[SystemAO] State: INITIALIZING\n");
            return Q_HANDLED();
        }

        case Q_INIT_SIG:
        {
            return tran(&readingConfig);
        }

        default:
        {
            return super(&alive);
        }
        }
    }

    Q_STATE_DEF(SystemAO, readingConfig)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            std::printf("[SystemAO] State: READING_CONFIG\n");
            // No self-POST here: this entry also runs inside QActive::start(),
            // before the FreeRTOS task exists. The event arrives on the next tick.
            configLoadTimer_.armX(CONFIG_LOAD_DELAY_TICKS, 0U);
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            configLoadTimer_.disarm();
            return Q_HANDLED();
        }

        case Signals::CONFIG_LOAD_REQ_SIG:
        {
            std::printf("[SystemAO] CONFIG_LOAD_REQ_SIG\n");
            const auto result = tryLoadAndActivateConfig(
                "[SystemAO] Configuration loaded successfully; starting system",
                "[SystemAO] Configuration missing or invalid -> first configuration");
            if (result == ConfigLoadResult::activated)
            {
                return tran(&operational);
            }
            if (result == ConfigLoadResult::storageError)
            {
                raiseCriticalFault(FaultCode::ConfigurationStorageFailure, true);
                return Q_HANDLED();
            }
            return tran(&firstConfiguration);
        }

        default:
        {
            return super(&initializing);
        }
        }
    }

    Q_STATE_DEF(SystemAO, firstConfiguration)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            std::printf("[SystemAO] State: FIRST_CONFIGURATION\n");
            auto *const firstConfigurationEvt =
                Q_NEW(QP::QEvt, static_cast<QP::QSignal>(Signals::DISPLAY_SHOW_FIRST_CONFIGURATION_SIG));
            QP::QF::PUBLISH(firstConfigurationEvt, this);
            //  TODO [Bluetooth provisioning]:
            //  provisioningAO_.POST(
            //      Q_NEW(QP::QEvt, static_cast<QP::QSignal>(Signals::BLE_PROVISIONING_START_REQ_SIG)),
            //      this);
            return Q_HANDLED();
        }

        case Signals::PROVISIONING_DONE_SIG:
        {
            const auto result = tryLoadAndActivateConfig(
                "[SystemAO] Initial configuration saved; starting system",
                "[SystemAO] Provisioning completed without a valid configuration");
            if (result == ConfigLoadResult::storageError)
            {
                raiseCriticalFault(FaultCode::ConfigurationStorageFailure, true);
                return Q_HANDLED();
            }
            if (result != ConfigLoadResult::activated)
            {
                raiseCriticalFault(FaultCode::ProvisioningInvalidConfiguration, true);
                return Q_HANDLED();
            }
            return tran(&operational);
        }

        case Signals::PROVISIONING_FAILED_SIG:
        case Signals::PROVISIONING_CANCELLED_SIG:
        {
            std::printf("[SystemAO] Initial provisioning failed or cancelled\n");
            raiseCriticalFault(FaultCode::ProvisioningAborted, true);
            return Q_HANDLED();
        }

        default:
        {
            return super(&initializing);
        }
        }
    }

    Q_STATE_DEF(SystemAO, operational)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            std::printf("[SystemAO] State: OPERATIONAL\n");
            operationalStableTimer_.armX(OPERATIONAL_STABLE_TICKS, 0U);
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            operationalStableTimer_.disarm();
            return Q_HANDLED();
        }

        case Signals::RECONFIGURE_REQ_SIG:
        {
            // TODO [Bluetooth / reconfiguration]:
            // provisioningAO_.POST(
            //     Q_NEW(QP::QEvt, static_cast<QP::QSignal>(Signals::PROVISIONING_RECONFIGURE_SIG)),
            //     this);
            return Q_HANDLED();
        }

        case Signals::CONFIG_CHANGED_SIG:
        {
            auto const &settings = *Q_EVT_CAST(ConfigurationSettingsEvt);
            if (settings.language >= configuration::Language::count ||
                settings.screensaverScreen >= configuration::ScreensaverScreen::count ||
                settings.homeScreen >= configuration::HomeScreen::count)
            {
                std::printf("[SystemAO] Ignoring invalid configuration settings update\n");
                return Q_HANDLED();
            }

            auto updatedConfiguration = activeConfiguration_;
            updatedConfiguration.language = settings.language;
            updatedConfiguration.screensaverScreen = settings.screensaverScreen;
            updatedConfiguration.homeScreen = settings.homeScreen;
            if (!configStore_.writeConfiguration(updatedConfiguration).has_value())
            {
                std::printf("[SystemAO] Failed to save configuration settings\n");
                raiseCriticalFault(FaultCode::ConfigurationStorageFailure, true);
                return Q_HANDLED();
            }

            activeConfiguration_ = updatedConfiguration;
            notifyDisplayConfigReady();
            return Q_HANDLED();
        }

        case Signals::PROVISIONING_DONE_SIG:
        {
            (void)tryLoadAndActivateConfig(
                "[SystemAO] Configuration updated",
                "[SystemAO] Updated configuration invalid; keeping active configuration");
            return Q_HANDLED();
        }

        case Signals::PROVISIONING_FAILED_SIG:
        case Signals::PROVISIONING_CANCELLED_SIG:
        {
            std::printf("[SystemAO] Reconfiguration aborted or failed; keeping active configuration\n");
            return Q_HANDLED();
        }

        case Signals::OPERATIONAL_STABLE_SIG:
        {
            retryAttempts_ = 0U;
            warningFaultActive_ = false;
            return Q_HANDLED();
        }

        default:
        {
            return super(&alive);
        }
        }
    }

    Q_STATE_DEF(SystemAO, faulted)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            std::printf("[SystemAO] State: FAULTED (code=0x%04lX, attempt=%u/%u)\n",
                        toHexCode(faultCode_),
                        retryAttempts_,
                        maxRecoveryAttempts_);

            if (faultRecoverable_ && (retryAttempts_ < maxRecoveryAttempts_))
            {
                retryTimer_.armX(RETRY_DELAY_TICKS, 0U);
            }
            else
            {
                std::printf("[SystemAO] Unrecoverable fault or max retries reached -> escalating to REBOOT\n");
                auto *const resetEvt =
                    Q_NEW(QP::QEvt, static_cast<QP::QSignal>(Signals::SYSTEM_RESET_REQ_SIG));
                POST(resetEvt, this);
            }
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            retryTimer_.disarm();
            return Q_HANDLED();
        }

        case Signals::RETRY_TIMEOUT_SIG:
        {
            ++retryAttempts_;
            return tran(&alive);
        }

        case Signals::SYSTEM_RESET_REQ_SIG:
        {
            return tran(&rebooting);
        }

        default:
        {
            return super(&QP::QHsm::top);
        }
        }
    }

    Q_STATE_DEF(SystemAO, rebooting)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            std::printf("[SystemAO] State: REBOOTING\n");
            retryTimer_.armX(REBOOT_GRACE_TICKS, 0U);
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            retryTimer_.disarm();
            return Q_HANDLED();
        }

        case Signals::RETRY_TIMEOUT_SIG:
        {
            std::printf("[SystemAO] Executing hardware reset now!\n");
            systemRestart_.restart();
            return Q_HANDLED();
        }

        default:
        {
            return super(&QP::QHsm::top);
        }
        }
    }

} // namespace runtime::actors
