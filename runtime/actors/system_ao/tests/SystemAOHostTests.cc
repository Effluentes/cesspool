#include <runtime/actors/system_ao/SystemAO.hh>

#include <array>
#include <cstdlib>
#include <deque>
#include <exception>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace
{
    using configuration::Configuration;
    using configuration::interface::ConfigReaderError;
    using configuration::interface::ConfigWriterError;
    using runtime::actors::Signals;

    class ConfigurationStoreMock final : public configuration::interface::ConfigurationStore
    {
    public:
        std::expected<Configuration, ConfigReaderError> readConfiguration() override
        {
            ++readCount;
            if (!readResults.empty())
            {
                auto result = std::move(readResults.front());
                readResults.pop_front();
                if (result.has_value())
                {
                    storedConfiguration = result.value();
                }
                return result;
            }

            if (storedConfiguration.has_value())
            {
                return storedConfiguration.value();
            }
            return std::unexpected(ConfigReaderError::CONFIGURATION_NOT_FOUND);
        }

        std::expected<void, ConfigWriterError> writeConfiguration(
            Configuration const &configuration) override
        {
            ++writeCount;
            if (!writeSucceeds)
            {
                return std::unexpected(ConfigWriterError::STORAGE_ERROR);
            }

            storedConfiguration = configuration;
            return {};
        }

        void enqueueRead(std::expected<Configuration, ConfigReaderError> result)
        {
            readResults.push_back(std::move(result));
        }

        std::size_t readCount{0U};
        std::size_t writeCount{0U};
        bool writeSucceeds{true};

    private:
        std::deque<std::expected<Configuration, ConfigReaderError>> readResults;
        std::optional<Configuration> storedConfiguration;
    };

    class ObserverAO final : public QP::QActive
    {
    public:
        ObserverAO() : QP::QActive(Q_STATE_CAST(&QP::QHsm::top)) {}
    };

    class SystemRestartMock final : public runtime::actors::common::interface::SystemRestart
    {
    public:
        void restart() noexcept override
        {
            ++callCount;
        }

        std::size_t callCount{0U};
    };

    class Fixture final
    {
    public:
        explicit Fixture(ConfigurationStoreMock &store)
            : systemAO(observerAO, store, restartMock)
        {
            QP::QF::init();
            QP::QF::psInit(
                subscriptions.data(),
                static_cast<::enum_t>(subscriptions.size()));
            QP::QF::poolInit(eventPool.data(), sizeof(eventPool), sizeof(eventPool.front()));

            systemAO.m_eQueue.init(systemQueue.data(), systemQueue.size());
            systemAO.setPrio(1U);
            QP::QF::add_(&systemAO);
            pthread_cond_init(&systemAO.m_osObject, nullptr);

            observerAO.m_eQueue.init(observerQueue.data(), observerQueue.size());
            observerAO.setPrio(2U);
            QP::QF::add_(&observerAO);
            pthread_cond_init(&observerAO.m_osObject, nullptr);
            observerAO.subscribe(static_cast<::enum_t>(Signals::CONFIG_LOADED_SIG));

            systemAO.init(0U);
        }

        ~Fixture()
        {
            pthread_cond_destroy(&systemAO.m_osObject);
            pthread_cond_destroy(&observerAO.m_osObject);
        }

        void dispatch(runtime::actors::Signals signal)
        {
            QP::QEvt event{};
            event.sig = static_cast<QP::QSignal>(signal);
            systemAO.dispatch(&event, 0U);
        }

        void drainSystemQueue()
        {
            while (auto const *event = systemAO.m_eQueue.get(0U))
            {
                systemAO.dispatch(event, 0U);
                QP::QF::gc(event);
            }
        }

        void tick(std::size_t count)
        {
            for (std::size_t tickCount{0U}; tickCount < count; ++tickCount)
            {
                QP::QF::tickX_(0U);
            }
        }

        std::size_t loadedSignalCount()
        {
            std::size_t count{0U};
            while (auto const *event = observerAO.m_eQueue.get(0U))
            {
                if (event->sig == static_cast<QP::QSignal>(Signals::CONFIG_LOADED_SIG))
                {
                    ++count;
                }
                QP::QF::gc(event);
            }
            return count;
        }

        bool hasArmedTimer() const
        {
            return !QP::QF::noTimeEvtsActiveX(0U);
        }

        std::array<QP::QSubscrList, Signals::MAX_SIG> subscriptions{};
        std::array<runtime::actors::LargestEvt, 16U> eventPool{};
        std::array<QP::QEvt const *, 8U> systemQueue{};
        std::array<QP::QEvt const *, 8U> observerQueue{};
        ObserverAO observerAO;
        SystemRestartMock restartMock;
        runtime::actors::SystemAO systemAO;
    };

    void check(bool condition, std::string_view message)
    {
        if (!condition)
        {
            throw std::runtime_error(std::string{message});
        }
    }

    Configuration validConfiguration()
    {
        Configuration configuration{};
        configuration.wifi.ssid = "house-wifi";
        configuration.wifi.password = "correct-horse";
        return configuration;
    }

    void validConfigurationIsActivated()
    {
        ConfigurationStoreMock store;
        store.enqueueRead(validConfiguration());
        Fixture fixture{store};

        fixture.drainSystemQueue();

        check(store.readCount == 1U, "expected one configuration read");
        check(store.writeCount == 0U, "loading a configuration must not write it");
        check(fixture.loadedSignalCount() == 1U, "expected CONFIG_LOADED_SIG");
    }

    void startupLoadsConfigurationOnEntry()
    {
        ConfigurationStoreMock store;
        store.enqueueRead(validConfiguration());
        Fixture fixture{store};

        fixture.drainSystemQueue();

        check(store.readCount == 1U, "readingConfig entry must request configuration");
        check(fixture.loadedSignalCount() == 1U, "startup load must publish CONFIG_LOADED_SIG");
    }

    void missingConfigurationWaitsForProvisioning()
    {
        ConfigurationStoreMock store;
        store.enqueueRead(std::unexpected(ConfigReaderError::CONFIGURATION_NOT_FOUND));
        Fixture fixture{store};

        fixture.drainSystemQueue();

        check(store.readCount == 1U, "startup must load configuration");
        check(store.writeCount == 0U, "missing configuration must not be overwritten");
        check(fixture.loadedSignalCount() == 0U, "missing configuration is not ready");

        store.enqueueRead(validConfiguration());
        fixture.dispatch(Signals::PROVISIONING_DONE_SIG);

        check(fixture.loadedSignalCount() == 1U, "provisioned configuration must be activated");
    }

    void readFailureDoesNotBecomeMissingConfiguration()
    {
        ConfigurationStoreMock store;
        store.enqueueRead(std::unexpected(ConfigReaderError::STORAGE_ERROR));
        Fixture fixture{store};

        fixture.drainSystemQueue();

        check(store.readCount == 1U, "storage errors must not be reinterpreted as missing");
        check(store.writeCount == 0U, "storage read errors must not overwrite configuration");
        check(fixture.loadedSignalCount() == 0U, "storage error must not activate configuration");
        check(fixture.hasArmedTimer(), "recoverable storage errors must schedule a retry");
    }

    void writeFailureSchedulesRecovery()
    {
        ConfigurationStoreMock store;
        store.writeSucceeds = false;
        store.enqueueRead(std::unexpected(ConfigReaderError::CONFIGURATION_NOT_FOUND));
        Fixture fixture{store};

        fixture.drainSystemQueue();

        check(store.readCount == 2U, "initialization must check storage before writing");
        check(store.writeCount == 1U, "expected the attempted initial write");
        check(fixture.loadedSignalCount() == 0U, "failed write must not activate configuration");
        check(fixture.hasArmedTimer(), "failed write must schedule recovery");
    }

    void firstConfigurationTransitionIsDeferred()
    {
        ConfigurationStoreMock store;
        store.enqueueRead(std::unexpected(ConfigReaderError::CONFIGURATION_NOT_FOUND));
        Fixture fixture{store};

        fixture.drainSystemQueue();
        const auto readCountBeforeChange = store.readCount;
        fixture.dispatch(Signals::CONFIG_CHANGED_SIG);
        fixture.drainSystemQueue();

        check(
            store.readCount == readCountBeforeChange + 1U,
            "firstConfiguration must transition on its queued event");
    }

    void faultedResetIsDeferred()
    {
        ConfigurationStoreMock store;
        Fixture fixture{store};
        runtime::actors::FaultRaisedEvt fault{};
        fault.sig = static_cast<QP::QSignal>(Signals::FAULT_RAISED_SIG);
        fault.severity = runtime::actors::FaultSeverity::Critical;
        fault.recoverable = false;

        fixture.systemAO.dispatch(&fault, 0U);
        fixture.drainSystemQueue();

        check(fixture.hasArmedTimer(), "faulted must queue a reset request before rebooting");
        check(fixture.restartMock.callCount == 0U, "reset must wait for rebooting timeout");
        fixture.dispatch(Signals::RETRY_TIMEOUT_SIG);
        check(fixture.restartMock.callCount == 1U, "rebooting timeout must invoke the restart port");
    }

    void retryLoadsConfigurationAgain()
    {
        ConfigurationStoreMock store;
        store.enqueueRead(std::unexpected(ConfigReaderError::STORAGE_ERROR));
        store.enqueueRead(validConfiguration());
        Fixture fixture{store};

        fixture.drainSystemQueue();
        fixture.dispatch(Signals::RETRY_TIMEOUT_SIG);
        fixture.drainSystemQueue();

        check(store.readCount == 2U, "retry must read configuration again");
        check(fixture.loadedSignalCount() == 1U, "successful retry must activate configuration");
    }

    void retryAfterWriteFailure()
    {
        ConfigurationStoreMock store;
        store.writeSucceeds = false;
        store.enqueueRead(std::unexpected(ConfigReaderError::CONFIGURATION_NOT_FOUND));
        Fixture fixture{store};

        fixture.drainSystemQueue();
        check(fixture.hasArmedTimer(), "failed provisioning write must schedule recovery");

        store.writeSucceeds = true;
        fixture.dispatch(Signals::RETRY_TIMEOUT_SIG);
        fixture.drainSystemQueue();

        check(store.writeCount == 2U, "retry must attempt the failed write again");
        check(fixture.loadedSignalCount() == 1U, "successful write retry must activate configuration");
    }

    void recoveryAttemptsAreCapped()
    {
        ConfigurationStoreMock store;
        for (std::size_t attempt{0U}; attempt < 8U; ++attempt)
        {
            store.enqueueRead(std::unexpected(ConfigReaderError::STORAGE_ERROR));
        }
        Fixture fixture{store};

        fixture.drainSystemQueue();
        for (std::size_t retry{0U}; retry < 3U; ++retry)
        {
            fixture.dispatch(Signals::RETRY_TIMEOUT_SIG);
            fixture.drainSystemQueue();
        }
        fixture.dispatch(Signals::RETRY_TIMEOUT_SIG);
        fixture.drainSystemQueue();

        check(store.readCount == 4U, "system must stop retrying after three recovery attempts");
        check(fixture.loadedSignalCount() == 0U, "failed recovery must not publish loaded state");
        check(fixture.restartMock.callCount == 1U, "retry limit must invoke the restart port");
    }

    void operationalStabilityResetsRetryCount()
    {
        ConfigurationStoreMock store;
        for (std::size_t failure{0U}; failure < 3U; ++failure)
        {
            store.enqueueRead(std::unexpected(ConfigReaderError::STORAGE_ERROR));
        }
        store.enqueueRead(validConfiguration());
        Fixture fixture{store};

        fixture.drainSystemQueue();
        for (std::size_t retry{0U}; retry < 3U; ++retry)
        {
            fixture.dispatch(Signals::RETRY_TIMEOUT_SIG);
            fixture.drainSystemQueue();
        }
        check(fixture.loadedSignalCount() == 1U, "third retry should activate valid configuration");

        fixture.tick(10000U);
        fixture.drainSystemQueue();
        runtime::actors::FaultRaisedEvt fault{};
        fault.sig = static_cast<QP::QSignal>(Signals::FAULT_RAISED_SIG);
        fault.severity = runtime::actors::FaultSeverity::Critical;
        fault.recoverable = true;
        fixture.systemAO.dispatch(&fault, 0U);
        fixture.drainSystemQueue();
        fixture.tick(200U);
        fixture.drainSystemQueue();

        check(
            fixture.restartMock.callCount == 0U,
            "operational stability must reset retries before a later fault");
    }

    void run(std::string_view testName)
    {
        if (testName == "valid")
        {
            validConfigurationIsActivated();
        }
        else if (testName == "missing")
        {
            missingConfigurationWaitsForProvisioning();
        }
        else if (testName == "startup-load")
        {
            startupLoadsConfigurationOnEntry();
        }
        else if (testName == "read-error")
        {
            readFailureDoesNotBecomeMissingConfiguration();
        }
        else if (testName == "write-error")
        {
            writeFailureSchedulesRecovery();
        }
        else if (testName == "first-transition")
        {
            firstConfigurationTransitionIsDeferred();
        }
        else if (testName == "faulted-reset")
        {
            faultedResetIsDeferred();
        }
        else if (testName == "retry")
        {
            retryLoadsConfigurationAgain();
        }
        else if (testName == "write-retry")
        {
            retryAfterWriteFailure();
        }
        else if (testName == "retry-limit")
        {
            recoveryAttemptsAreCapped();
        }
        else if (testName == "stable-reset")
        {
            operationalStabilityResetsRetryCount();
        }
        else
        {
            throw std::runtime_error("unknown test name");
        }
    }
}

void QP::QF_onClockTick(void)
{
}

void QP::QF::onStartup(void)
{
}

void QP::QF::onCleanup(void)
{
}

extern "C" void Q_onAssert(char_t const * const module, int_t const location)
{
    std::cerr << "QP assertion in " << module << ':' << location << '\n';
    std::abort();
}

int main(int argc, char **argv)
{
    if (argc != 2)
    {
        std::cerr << "usage: SystemAOHostTests <valid|startup-load|missing|read-error|write-error|first-transition|faulted-reset|retry|write-retry|retry-limit|stable-reset>\n";
        return 2;
    }

    try
    {
        run(argv[1]);
        std::cout << argv[1] << ": passed\n";
        return 0;
    }
    catch (std::exception const &error)
    {
        std::cerr << argv[1] << ": " << error.what() << '\n';
        return 1;
    }
}
