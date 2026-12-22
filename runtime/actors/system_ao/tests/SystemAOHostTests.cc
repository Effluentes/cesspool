#include <runtime/actors/system_ao/SystemAO.hh>
#include <runtime/actors/display_ao/DisplayAO.hh>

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
    using runtime::actors::ConfigurationSettingsEvt;
    using runtime::actors::Signals;

    class DisplayMock final : public human_machine_interface::interface::Display
    {
    public:
        void showScreen(
            human_machine_interface::interface::DisplayScreen value,
            human_machine_interface::interface::DisplayContent const &content,
            std::uint8_t) override
        {
            screen = value;
            title = content.title != nullptr ? content.title : "";
        }

        human_machine_interface::interface::DisplayInput readInput() override
        {
            return human_machine_interface::interface::DisplayInput::NONE;
        }

        human_machine_interface::interface::DisplayScreen screen{
            human_machine_interface::interface::DisplayScreen::SPLASH};
        std::string_view title;
    };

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
                    storedConfiguration_ = result.value();
                }
                return result;
            }

            if (storedConfiguration_.has_value())
            {
                return storedConfiguration_.value();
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
            storedConfiguration_ = configuration;
            return {};
        }

        std::optional<Configuration> storedConfiguration() const
        {
            return storedConfiguration_;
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
        std::optional<Configuration> storedConfiguration_;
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
            : displayAO(display),
              systemAO(observerAO, store, restartMock)
        {
            QP::QF::init();
            QP::QF::psInit(
                subscriptions.data(),
                static_cast<::enum_t>(subscriptions.size()));
            QP::QF::poolInit(eventPool.data(), sizeof(eventPool), sizeof(eventPool.front()));

            displayAO.m_eQueue.init(displayQueue.data(), displayQueue.size());
            displayAO.setPrio(1U);
            QP::QF::add_(&displayAO);
            pthread_cond_init(&displayAO.m_osObject, nullptr);

            systemAO.m_eQueue.init(systemQueue.data(), systemQueue.size());
            systemAO.setPrio(3U);
            QP::QF::add_(&systemAO);
            pthread_cond_init(&systemAO.m_osObject, nullptr);

            observerAO.m_eQueue.init(observerQueue.data(), observerQueue.size());
            observerAO.setPrio(2U);
            QP::QF::add_(&observerAO);
            pthread_cond_init(&observerAO.m_osObject, nullptr);
            observerAO.subscribe(static_cast<::enum_t>(Signals::CONFIG_LOADED_SIG));
            observerAO.subscribe(static_cast<::enum_t>(Signals::DISPLAY_SHOW_FIRST_CONFIGURATION_SIG));
            observerAO.subscribe(static_cast<::enum_t>(Signals::DISPLAY_SHOW_ERROR_SIG));

            displayAO.init(0U);
            systemAO.init(0U);
        }

        ~Fixture()
        {
            pthread_cond_destroy(&displayAO.m_osObject);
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

        void drainDisplayQueue()
        {
            while (auto const *event = displayAO.m_eQueue.get(0U))
            {
                displayAO.dispatch(event, 0U);
                QP::QF::gc(event);
            }
        }

        std::size_t publishedSignalCount(Signals signal)
        {
            while (auto const *event = observerAO.m_eQueue.get(0U))
            {
                const auto signalIndex = static_cast<std::size_t>(event->sig);
                if (signalIndex < observedSignalCounts.size())
                {
                    ++observedSignalCounts[signalIndex];
                }
                QP::QF::gc(event);
            }
            return observedSignalCounts[static_cast<std::size_t>(signal)];
        }

        bool hasArmedTimer() const
        {
            return !QP::QF::noTimeEvtsActiveX(0U);
        }

        std::array<QP::QSubscrList, Signals::MAX_SIG> subscriptions{};
        std::array<runtime::actors::LargestEvt, 16U> eventPool{};
        std::array<QP::QEvt const *, 8U> displayQueue{};
        std::array<QP::QEvt const *, 8U> systemQueue{};
        std::array<QP::QEvt const *, 8U> observerQueue{};
        std::array<std::size_t, Signals::MAX_SIG> observedSignalCounts{};
        DisplayMock display;
        runtime::actors::DisplayAO displayAO;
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
        fixture.drainDisplayQueue();

        check(store.readCount == 1U, "expected one configuration read");
        check(store.writeCount == 0U, "loading a configuration must not write it");
        check(
            fixture.publishedSignalCount(Signals::CONFIG_LOADED_SIG) == 1U,
            "expected CONFIG_LOADED_SIG");
        check(
            fixture.display.screen == human_machine_interface::interface::DisplayScreen::POST_SPLASH,
            "loaded configuration must move the display past the splash screen");
    }

    void startupLoadsConfigurationOnEntry()
    {
        ConfigurationStoreMock store;
        store.enqueueRead(validConfiguration());
        Fixture fixture{store};

        fixture.drainSystemQueue();
        fixture.drainDisplayQueue();

        check(store.readCount == 1U, "readingConfig entry must request configuration");
        check(
            fixture.publishedSignalCount(Signals::CONFIG_LOADED_SIG) == 1U,
            "startup load must publish CONFIG_LOADED_SIG");
    }

    void missingConfigurationWaitsForProvisioning()
    {
        ConfigurationStoreMock store;
        store.enqueueRead(std::unexpected(ConfigReaderError::CONFIGURATION_NOT_FOUND));
        Fixture fixture{store};

        fixture.drainSystemQueue();
        fixture.drainDisplayQueue();

        check(store.readCount == 1U, "startup must load configuration");
        check(store.writeCount == 0U, "missing configuration must not be overwritten");
        check(fixture.publishedSignalCount(Signals::CONFIG_LOADED_SIG) == 0U, "missing configuration is not ready");
        check(
            fixture.publishedSignalCount(Signals::DISPLAY_SHOW_FIRST_CONFIGURATION_SIG) == 1U,
            "missing configuration must announce the first-configuration screen");
        check(
            fixture.display.screen == human_machine_interface::interface::DisplayScreen::FIRST_CONFIGURATION,
            "DisplayAO must show first configuration when credentials are missing");

        store.enqueueRead(validConfiguration());
        fixture.dispatch(Signals::PROVISIONING_DONE_SIG);
        fixture.drainDisplayQueue();

        check(
            fixture.publishedSignalCount(Signals::CONFIG_LOADED_SIG) == 1U,
            "provisioned configuration must be activated");
        check(
            fixture.display.screen == human_machine_interface::interface::DisplayScreen::POST_SPLASH,
            "first-configuration screen must react to CONFIG_LOADED_SIG");
    }

    void readFailureDoesNotBecomeMissingConfiguration()
    {
        ConfigurationStoreMock store;
        store.enqueueRead(std::unexpected(ConfigReaderError::STORAGE_ERROR));
        Fixture fixture{store};

        fixture.drainSystemQueue();
        fixture.drainDisplayQueue();

        check(store.readCount == 1U, "storage errors must not be reinterpreted as missing");
        check(store.writeCount == 0U, "storage read errors must not overwrite configuration");
        check(
            fixture.publishedSignalCount(Signals::CONFIG_LOADED_SIG) == 0U,
            "storage error must not activate configuration");
        check(
            fixture.publishedSignalCount(Signals::DISPLAY_SHOW_ERROR_SIG) == 1U,
            "storage error must request the error screen");
        check(
            fixture.display.screen == human_machine_interface::interface::DisplayScreen::ERROR,
            "DisplayAO must show ERROR after a critical fault");
        check(fixture.hasArmedTimer(), "recoverable storage errors must schedule a retry");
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
        fixture.drainDisplayQueue();
        fixture.dispatch(Signals::RETRY_TIMEOUT_SIG);
        fixture.drainSystemQueue();
        fixture.drainDisplayQueue();

        check(store.readCount == 2U, "retry must read configuration again");
        check(
            fixture.publishedSignalCount(Signals::CONFIG_LOADED_SIG) == 1U,
            "successful retry must activate configuration");
        check(
            fixture.display.screen == human_machine_interface::interface::DisplayScreen::POST_SPLASH,
            "successful retry must leave the display error screen");
    }

    void configurationChangesAreWrittenBySystemAO()
    {
        ConfigurationStoreMock store;
        store.enqueueRead(validConfiguration());
        Fixture fixture{store};

        fixture.drainSystemQueue();
        fixture.drainDisplayQueue();
        fixture.tick(3000U);
        fixture.drainDisplayQueue();

        auto *const settings =
            Q_NEW(ConfigurationSettingsEvt, static_cast<QP::QSignal>(Signals::CONFIG_CHANGED_SIG));
        settings->language = configuration::Language::polish;
        settings->screensaverScreen = configuration::ScreensaverScreen::sensors;
        settings->homeScreen = configuration::HomeScreen::sensors;
        QP::QF::PUBLISH(settings, &fixture.displayAO);
        fixture.drainSystemQueue();
        fixture.drainDisplayQueue();

        const auto storedConfiguration = store.storedConfiguration();
        check(store.readCount == 1U, "only SystemAO should read configuration storage");
        check(store.writeCount == 1U, "SystemAO must persist settings updates");
        check(storedConfiguration.has_value(), "updated configuration must be stored");
        check(
            storedConfiguration->language == configuration::Language::polish,
            "language update must be persisted");
        check(
            storedConfiguration->screensaverScreen == configuration::ScreensaverScreen::sensors,
            "screensaver update must be persisted");
        check(
            storedConfiguration->homeScreen == configuration::HomeScreen::sensors,
            "home screen update must be persisted");
        check(
            fixture.publishedSignalCount(Signals::CONFIG_LOADED_SIG) == 2U,
            "SystemAO must publish the persisted settings state");
        check(
            fixture.display.title == "MENU GLOWNE",
            "DisplayAO must apply the persisted settings state");
    }

    void configurationWriteFailureShowsError()
    {
        ConfigurationStoreMock store;
        store.enqueueRead(validConfiguration());
        store.writeSucceeds = false;
        Fixture fixture{store};

        fixture.drainSystemQueue();
        fixture.drainDisplayQueue();
        fixture.tick(3000U);
        fixture.drainDisplayQueue();

        auto *const settings =
            Q_NEW(ConfigurationSettingsEvt, static_cast<QP::QSignal>(Signals::CONFIG_CHANGED_SIG));
        settings->language = configuration::Language::polish;
        settings->screensaverScreen = configuration::ScreensaverScreen::sensors;
        settings->homeScreen = configuration::HomeScreen::sensors;
        QP::QF::PUBLISH(settings, &fixture.displayAO);
        fixture.drainSystemQueue();
        fixture.drainDisplayQueue();

        check(store.writeCount == 1U, "settings updates must be written by SystemAO");
        check(
            fixture.publishedSignalCount(Signals::CONFIG_LOADED_SIG) == 1U,
            "failed writes must not publish the unpersisted settings state");
        check(
            fixture.publishedSignalCount(Signals::DISPLAY_SHOW_ERROR_SIG) == 1U,
            "failed settings writes must publish the error screen request");
        check(
            fixture.display.screen == human_machine_interface::interface::DisplayScreen::ERROR,
            "failed settings writes must display ERROR");
        check(fixture.hasArmedTimer(), "failed settings writes must schedule recovery");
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
        fixture.drainDisplayQueue();
        for (std::size_t retry{0U}; retry < 3U; ++retry)
        {
            fixture.dispatch(Signals::RETRY_TIMEOUT_SIG);
            fixture.drainSystemQueue();
            fixture.drainDisplayQueue();
        }
        fixture.dispatch(Signals::RETRY_TIMEOUT_SIG);
        fixture.drainSystemQueue();
        fixture.drainDisplayQueue();

        check(store.readCount == 4U, "system must stop retrying after three recovery attempts");
        check(
            fixture.publishedSignalCount(Signals::CONFIG_LOADED_SIG) == 0U,
            "failed recovery must not publish loaded state");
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
        fixture.drainDisplayQueue();
        for (std::size_t retry{0U}; retry < 3U; ++retry)
        {
            fixture.dispatch(Signals::RETRY_TIMEOUT_SIG);
            fixture.drainSystemQueue();
            fixture.drainDisplayQueue();
        }
        check(
            fixture.publishedSignalCount(Signals::CONFIG_LOADED_SIG) == 1U,
            "third retry should activate valid configuration");

        fixture.tick(10000U);
        fixture.drainSystemQueue();
        fixture.drainDisplayQueue();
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
        else if (testName == "faulted-reset")
        {
            faultedResetIsDeferred();
        }
        else if (testName == "retry")
        {
            retryLoadsConfigurationAgain();
        }
        else if (testName == "configuration-update")
        {
            configurationChangesAreWrittenBySystemAO();
        }
        else if (testName == "configuration-write-error")
        {
            configurationWriteFailureShowsError();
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
        std::cerr << "usage: SystemAOHostTests <valid|startup-load|missing|read-error|faulted-reset|retry|configuration-update|configuration-write-error|retry-limit|stable-reset>\n";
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
