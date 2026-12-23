#include "runtime/actors/system_ao/SystemAO.hh"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <runtime/actors/common/EventBus.hh>
#include <runtime/actors/common/TimeTicks.hh>

namespace runtime::actors
{
    namespace
    {
        using namespace std::chrono_literals;

        constexpr QP::QTimeEvtCtr CONFIG_LOAD_DELAY_TICKS = toQpTicks(1ms);
        constexpr QP::QTimeEvtCtr RETRY_DELAY_TICKS = toQpTicks(2s);
        constexpr QP::QTimeEvtCtr REBOOT_GRACE_TICKS = toQpTicks(200ms);
        constexpr QP::QTimeEvtCtr OPERATIONAL_STABLE_TICKS = toQpTicks(10s);
    } // namespace

    SystemAO::SystemAO(
        QP::QActive &provisioningAO,
        QP::QActive &networkAO,
        configuration::interface::ConfigurationStore &configStore,
        common::interface::SystemRestart &systemRestart,
        connectivity::interface::EntropySource &entropy,
        observability::logs::LogEmitter logEmitter) noexcept
        : QP::QActive(Q_STATE_CAST(&SystemAO::initial)),
          provisioningAO_(provisioningAO),
          networkAO_(networkAO),
          configStore_(configStore),
          systemRestart_(systemRestart),
          entropy_(entropy),
          logger_(observability::logs::scopes::SYSTEM_AO, logEmitter),
          retryTimer_(this, std::to_underlying(Signals::RETRY_TIMEOUT_SIG), 0U),
          operationalStableTimer_(this, std::to_underlying(Signals::OPERATIONAL_STABLE_SIG), 0U),
          configLoadTimer_(this, std::to_underlying(Signals::CONFIG_LOAD_REQ_SIG), 0U)
    {
    }

    void SystemAO::raiseCriticalFault(FaultCode code, bool recoverable) noexcept
    {
        bus::publish<Signals::DISPLAY_SHOW_ERROR_SIG>(this);
        bus::post<Signals::FAULT_RAISED_SIG>(
            *this,
            this,
            [code, recoverable](FaultRaisedEvt &fault) noexcept
            {
                fault.faultCode = code;
                fault.severity = FaultSeverity::Critical;
                fault.recoverable = recoverable;
            });
    }

    void SystemAO::notifyDisplayConfigReady() noexcept
    {
        bus::publish<Signals::CONFIG_LOADED_SIG>(
            this,
            [this](ConfigurationSettingsEvt &evt) noexcept
            {
                evt.language = activeConfiguration_.language;
                evt.screensaverScreen = activeConfiguration_.screensaverScreen;
                evt.homeScreen = activeConfiguration_.homeScreen;
            });
    }

    void SystemAO::requestNetworkConnection() noexcept
    {
        bus::post<Signals::WIFI_CONNECT_REQ_SIG>(
            networkAO_,
            this,
            [this](WifiConnectEvt &evt) noexcept
            {
                evt.credentials = activeConfiguration_.wifi;
                evt.mode = WifiConnectMode::persistent;
                evt.token = 0U;
            });
    }

    // Second phase of provisioning: only credentials that already produced a working link
    // get here. A storage failure is reported to the user instead of raising a fault.
    void SystemAO::commitProvisionedNetwork(ProvisionedNetworkEvt const &network) noexcept
    {
        auto updatedConfiguration = activeConfiguration_;
        updatedConfiguration.wifi = network.credentials;
        updatedConfiguration.serverUrl = network.serverUrl;
        if (updatedConfiguration.deviceCredential.empty() ||
            updatedConfiguration.serverUrl != activeConfiguration_.serverUrl)
        {
            // Each server gets its own secret: one server cannot impersonate us at another.
            updatedConfiguration.deviceCredential = generateDeviceCredential();
        }
        if (!configStore_.writeConfiguration(updatedConfiguration).has_value())
        {
            logger_.error("Failed to store verified Wi-Fi credentials");
            bus::post<Signals::WIFI_CREDENTIALS_STORE_FAILED_SIG>(provisioningAO_, this);
            return;
        }
        activeConfiguration_ = updatedConfiguration;
        logger_.info("Verified Wi-Fi credentials stored");
        bus::post<Signals::WIFI_CREDENTIALS_STORED_SIG>(provisioningAO_, this);
    }

    configuration::DeviceCredential SystemAO::generateDeviceCredential() noexcept
    {
        configuration::DeviceCredential credential{};
        std::uint32_t word = 0U;
        for (std::size_t index = 0U; index < credential.bytes.size(); ++index)
        {
            const auto shift = 8U * (index % sizeof(word));
            if (shift == 0U)
            {
                word = entropy_.next();
            }
            credential.bytes[index] = static_cast<std::uint8_t>((word >> shift) & 0xFFU);
        }
        return credential;
    }

    // Records migrated from schema 5 have no credential yet.
    void SystemAO::ensureDeviceCredential() noexcept
    {
        if (!activeConfiguration_.deviceCredential.empty())
        {
            return;
        }
        auto updatedConfiguration = activeConfiguration_;
        updatedConfiguration.deviceCredential = generateDeviceCredential();
        if (!configStore_.writeConfiguration(updatedConfiguration).has_value())
        {
            // Without a stored identity the device works locally and stays off the server.
            logger_.error("Failed to store the device credential; server sync disabled");
            return;
        }
        activeConfiguration_ = updatedConfiguration;
        logger_.info("Device credential generated");
    }

    void SystemAO::announceServer() noexcept
    {
        bus::publish<Signals::SERVER_SELECTED_SIG>(
            this,
            [this](ServerSelectedEvt &evt) noexcept
            {
                evt.url = activeConfiguration_.serverUrl;
                evt.credential = activeConfiguration_.deviceCredential;
            });
    }

    SystemAO::ConfigLoadResult SystemAO::tryLoadAndActivateConfig() noexcept
    {
        const auto configuration = configStore_.readConfiguration();
        if (!configuration.has_value())
        {
            if (configuration.error() == configuration::interface::ConfigReaderError::STORAGE_ERROR)
            {
                logger_.error("Configuration storage read failed");
                return ConfigLoadResult::storageError;
            }
            return ConfigLoadResult::unavailable;
        }

        if (configuration->wifi.ssid.empty())
        {
            return ConfigLoadResult::unavailable;
        }

        activeConfiguration_ = configuration.value();
        hasConfiguration_ = true;
        ensureDeviceCredential();
        announceServer();
        notifyDisplayConfigReady();
        return ConfigLoadResult::activated;
    }

    Q_STATE_DEF(SystemAO, initial)
    {
        (void)e;
        logger_.info("Initializing SystemAO");
        bus::subscribe<Signals::CONFIG_CHANGED_SIG>(*this);
        bus::subscribe<Signals::SYSTEM_RESET_REQ_SIG>(*this);
        bus::subscribe<Signals::FACTORY_RESET_REQ_SIG>(*this);
        bus::subscribe<Signals::WIFI_CREDENTIALS_VERIFIED_SIG>(*this);
        bus::subscribe<Signals::PROVISIONING_DONE_SIG>(*this);
        bus::subscribe<Signals::PROVISIONING_FAILED_SIG>(*this);
        bus::subscribe<Signals::PROVISIONING_CANCELLED_SIG>(*this);
        return tran(&alive);
    }

    Q_STATE_DEF(SystemAO, alive)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            logger_.info("State: ALIVE");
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
                logger_.warn("Warning fault raised (code={})", std::to_underlying(faultCode_));
                return Q_HANDLED();
            }

            faultRecoverable_ = fault.recoverable;
            logger_.error(
                "Critical fault raised (code={}, recoverable={})",
                std::to_underlying(faultCode_),
                faultRecoverable_);
            return tran(&faulted);
        }

        case Signals::SYSTEM_RESET_REQ_SIG:
        {
            logger_.warn("System reset requested");
            return tran(&rebooting);
        }

        case Signals::FACTORY_RESET_REQ_SIG:
        {
            logger_.warn("Factory reset requested; erasing stored configuration");
            if (!configStore_.eraseConfiguration().has_value())
            {
                logger_.error("Failed to erase configuration during factory reset");
                raiseCriticalFault(FaultCode::ConfigurationStorageFailure, false);
                return Q_HANDLED();
            }
            activeConfiguration_ = {};
            hasConfiguration_ = false;
            return tran(&rebooting);
        }

        case Signals::WIFI_CREDENTIALS_VERIFIED_SIG:
        {
            commitProvisionedNetwork(*Q_EVT_CAST(ProvisionedNetworkEvt));
            return Q_HANDLED();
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
            logger_.info("State: INITIALIZING");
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
            logger_.info("State: READING_CONFIG");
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
            const auto result = tryLoadAndActivateConfig();
            if (result == ConfigLoadResult::activated)
            {
                logger_.info("Configuration loaded; entering OPERATIONAL");
                requestNetworkConnection();
                return tran(&operational);
            }
            if (result == ConfigLoadResult::storageError)
            {
                raiseCriticalFault(FaultCode::ConfigurationStorageFailure, true);
                return Q_HANDLED();
            }
            logger_.warn("Configuration missing or invalid; entering FIRST_CONFIGURATION");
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
            logger_.info("State: FIRST_CONFIGURATION");
            bus::publish<Signals::DISPLAY_SHOW_FIRST_CONFIGURATION_SIG>(this);
            bus::post<Signals::CONFIGURATION_MISSING_SIG>(provisioningAO_, this);
            return Q_HANDLED();
        }

        case Signals::PROVISIONING_DONE_SIG:
        {
            const auto result = tryLoadAndActivateConfig();
            if (result == ConfigLoadResult::storageError)
            {
                raiseCriticalFault(FaultCode::ConfigurationStorageFailure, true);
                return Q_HANDLED();
            }
            if (result != ConfigLoadResult::activated)
            {
                logger_.error("Provisioning completed without a valid configuration");
                raiseCriticalFault(FaultCode::ProvisioningInvalidConfiguration, true);
                return Q_HANDLED();
            }
            logger_.info("Initial configuration saved; entering OPERATIONAL");
            return tran(&operational);
        }

        case Signals::PROVISIONING_FAILED_SIG:
        case Signals::PROVISIONING_CANCELLED_SIG:
        {
            logger_.warn("Initial provisioning failed or cancelled");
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
            logger_.info("State: OPERATIONAL");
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
            bus::post<Signals::PROVISIONING_RECONFIGURE_SIG>(provisioningAO_, this);
            return Q_HANDLED();
        }

        case Signals::CONFIG_CHANGED_SIG:
        {
            auto const &settings = *Q_EVT_CAST(ConfigurationSettingsEvt);
            if (!configuration::isValid(settings.language) ||
                !configuration::isValid(settings.screensaverScreen) ||
                !configuration::isValid(settings.homeScreen))
            {
                logger_.warn("Ignoring invalid configuration settings update");
                return Q_HANDLED();
            }

            if (settings.language == activeConfiguration_.language &&
                settings.screensaverScreen == activeConfiguration_.screensaverScreen &&
                settings.homeScreen == activeConfiguration_.homeScreen)
            {
                // Confirm without a flash write: the server resends settings after every boot.
                notifyDisplayConfigReady();
                return Q_HANDLED();
            }

            auto updatedConfiguration = activeConfiguration_;
            updatedConfiguration.language = settings.language;
            updatedConfiguration.screensaverScreen = settings.screensaverScreen;
            updatedConfiguration.homeScreen = settings.homeScreen;
            if (!configStore_.writeConfiguration(updatedConfiguration).has_value())
            {
                logger_.error("Failed to save configuration settings");
                raiseCriticalFault(FaultCode::ConfigurationStorageFailure, true);
                return Q_HANDLED();
            }

            activeConfiguration_ = updatedConfiguration;
            notifyDisplayConfigReady();
            logger_.info("Configuration settings persisted");
            return Q_HANDLED();
        }

        case Signals::PROVISIONING_DONE_SIG:
        {
            if (tryLoadAndActivateConfig() == ConfigLoadResult::activated)
            {
                logger_.info("Configuration updated via provisioning");
            }
            else
            {
                logger_.warn("Updated configuration invalid; keeping active configuration");
            }
            return Q_HANDLED();
        }

        case Signals::PROVISIONING_FAILED_SIG:
        case Signals::PROVISIONING_CANCELLED_SIG:
        {
            logger_.warn("Reconfiguration aborted or failed; keeping active configuration");
            requestNetworkConnection();
            return Q_HANDLED();
        }

        case Signals::OPERATIONAL_STABLE_SIG:
        {
            retryAttempts_ = 0U;
            warningFaultActive_ = false;
            logger_.info("System operational stability reached; retry counter reset");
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
            logger_.error(
                "State: FAULTED (code={}, attempt={}/{})",
                std::to_underlying(faultCode_),
                retryAttempts_,
                maxRecoveryAttempts_);

            if (faultRecoverable_ && (retryAttempts_ < maxRecoveryAttempts_))
            {
                retryTimer_.armX(RETRY_DELAY_TICKS, 0U);
            }
            else
            {
                logger_.fatal("Unrecoverable fault or max retries reached; escalating to REBOOT");
                bus::post<Signals::SYSTEM_RESET_REQ_SIG>(*this, this);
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
            logger_.warn("State: REBOOTING");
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
            logger_.fatal("Executing hardware reset");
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
