#include <catch2/catch_test_macros.hpp>

#include <runtime/actors/display_ao/DisplayAO.hh>
#include <runtime/actors/system_ao/SystemAO.hh>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <expected>
#include <iostream>
#include <optional>
#include <string_view>

namespace
{
    using configuration::settings::Configuration;
    using configuration::settings::HomeScreen;
    using configuration::settings::Language;
    using configuration::settings::ScreensaverScreen;
    using configuration::settings::interface::ConfigReaderError;
    using configuration::settings::interface::ConfigWriterError;
    using human_machine_interface::display::interface::DisplayContent;
    using human_machine_interface::display::interface::DisplayScreen;
    using human_machine_interface::input::interface::InputEvent;
    using runtime::actors::PreferencesEvt;
    using runtime::actors::FaultRaisedEvt;
    using runtime::actors::FaultSeverity;
    using runtime::actors::Signals;

    class DisplayMock final : public human_machine_interface::display::interface::Display
    {
    public:
        void showScreen(
            DisplayScreen value,
            DisplayContent const &content,
            std::uint8_t) override
        {
            screen = value;
            title = content.title != nullptr ? content.title : "";
            ++renderCount;
        }

        DisplayScreen screen{DisplayScreen::splash};
        std::string_view title{};
        std::size_t renderCount{0U};
    };

    class InputMock final : public human_machine_interface::input::interface::InputDevice
    {
    public:
        void setListener(human_machine_interface::input::interface::InputListener &listener) noexcept override
        {
            listener_ = &listener;
        }

        std::expected<void, human_machine_interface::input::interface::InputError> start() noexcept override
        {
            return {};
        }

        void press(InputEvent event)
        {
            REQUIRE(listener_ != nullptr);
            listener_->onInput(event);
        }

    private:
        human_machine_interface::input::interface::InputListener *listener_{nullptr};
    };

    class ConfigurationStoreMock final : public configuration::settings::interface::ConfigurationStore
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
            return std::unexpected(ConfigReaderError::configurationNotFound);
        }

        std::expected<void, ConfigWriterError> writeConfiguration(
            Configuration const &configuration) override
        {
            ++writeCount;
            if (!configuration::settings::isValid(configuration))
            {
                return std::unexpected(ConfigWriterError::invalidArgument);
            }
            if (!writeSucceeds)
            {
                return std::unexpected(ConfigWriterError::storageError);
            }
            storedConfiguration_ = configuration;
            return {};
        }

        std::expected<void, ConfigWriterError> eraseConfiguration() override
        {
            ++eraseCount;
            if (!writeSucceeds)
            {
                return std::unexpected(ConfigWriterError::storageError);
            }
            storedConfiguration_.reset();
            return {};
        }

        [[nodiscard]] std::optional<Configuration> storedConfiguration() const
        {
            return storedConfiguration_;
        }

        void enqueueRead(std::expected<Configuration, ConfigReaderError> result)
        {
            readResults.push_back(std::move(result));
        }

        std::size_t readCount{0U};
        std::size_t writeCount{0U};
        std::size_t eraseCount{0U};
        bool writeSucceeds{true};

    private:
        std::deque<std::expected<Configuration, ConfigReaderError>> readResults{};
        std::optional<Configuration> storedConfiguration_{};
    };

    class ObserverAO final : public QP::QActive
    {
    public:
        ObserverAO() : QP::QActive(Q_STATE_CAST(&QP::QHsm::top)) {}
    };

    class SystemRestartMock final : public device::restart::interface::SystemRestart
    {
    public:
        void restart() noexcept override
        {
            ++callCount;
        }

        std::size_t callCount{0U};
    };

    class EntropyMock final : public security::entropy::interface::EntropySource
    {
    public:
        std::uint32_t next() noexcept override
        {
            return ++value_;
        }

    private:
        std::uint32_t value_{0U};
    };

    class Fixture final
    {
    public:
        explicit Fixture(ConfigurationStoreMock &store)
            : displayAO(display, input),
              systemAO(observerAO, observerAO, store, restartMock, entropyMock)
        {
            QP::QF::init();
            QP::QF::psInit(
                subscriptions.data(),
                static_cast<::enum_t>(subscriptions.size()));
            QP::QF::poolInit(smallPool.data(), sizeof(smallPool), sizeof(smallPool.front()));
            QP::QF::poolInit(mediumPool.data(), sizeof(mediumPool), sizeof(mediumPool.front()));

            displayAO.m_eQueue.init(displayQueue.data(), displayQueue.size());
            displayAO.setPrio(1U);
            QP::QF::add_(&displayAO);
            pthread_cond_init(&displayAO.m_osObject, nullptr);

            observerAO.m_eQueue.init(observerQueue.data(), observerQueue.size());
            observerAO.setPrio(2U);
            QP::QF::add_(&observerAO);
            pthread_cond_init(&observerAO.m_osObject, nullptr);

            systemAO.m_eQueue.init(systemQueue.data(), systemQueue.size());
            systemAO.setPrio(4U);
            QP::QF::add_(&systemAO);
            pthread_cond_init(&systemAO.m_osObject, nullptr);

            observerAO.subscribe(static_cast<::enum_t>(Signals::CONFIG_LOADED_SIG));
            observerAO.subscribe(static_cast<::enum_t>(Signals::DISPLAY_SHOW_FIRST_CONFIGURATION_SIG));
            observerAO.subscribe(static_cast<::enum_t>(Signals::DISPLAY_SHOW_ERROR_SIG));

            displayAO.init(0U);
            systemAO.init(0U);
        }

        ~Fixture()
        {
            // Reset QF registries/timers before destroying AOs so Catch2 tests stay isolated.
            QP::QF::init();
            pthread_cond_destroy(&displayAO.m_osObject);
            pthread_cond_destroy(&systemAO.m_osObject);
            pthread_cond_destroy(&observerAO.m_osObject);
        }

        Fixture(Fixture const &) = delete;
        Fixture &operator=(Fixture const &) = delete;

        void dispatchToSystem(Signals signal)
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

        void drainDisplayQueue()
        {
            while (auto const *event = displayAO.m_eQueue.get(0U))
            {
                displayAO.dispatch(event, 0U);
                QP::QF::gc(event);
            }
        }

        void drainAll()
        {
            drainSystemQueue();
            drainDisplayQueue();
        }

        void tick(std::size_t count)
        {
            for (std::size_t tickCount{0U}; tickCount < count; ++tickCount)
            {
                QP::QF::tickX_(0U);
            }
        }

        void advanceStartupLoad()
        {
            tick(1U);
            drainAll();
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

        [[nodiscard]] bool hasArmedTimer() const
        {
            return !QP::QF::noTimeEvtsActiveX(0U);
        }

        std::array<QP::QSubscrList, Signals::MAX_SIG> subscriptions{};
        alignas(void *) std::array<QP::QEvt, 32U> smallPool{};
        alignas(void *) std::array<runtime::actors::LargestEvt, 16U> mediumPool{};
        std::array<QP::QEvt const *, 10U> displayQueue{};
        std::array<QP::QEvt const *, 10U> systemQueue{};
        std::array<QP::QEvt const *, 10U> observerQueue{};
        std::array<std::size_t, Signals::MAX_SIG> observedSignalCounts{};
        DisplayMock display{};
        InputMock input{};
        runtime::actors::DisplayAO displayAO;
        ObserverAO observerAO{};
        SystemRestartMock restartMock{};
        EntropyMock entropyMock{};
        runtime::actors::SystemAO systemAO;
    };

    Configuration validConfiguration(
        HomeScreen homeScreen = HomeScreen::tankLevel,
        ScreensaverScreen screensaver = ScreensaverScreen::disabled,
        Language language = Language::english)
    {
        Configuration configuration{};
        configuration.preferences.language = language;
        configuration.preferences.screensaverScreen = screensaver;
        configuration.preferences.homeScreen = homeScreen;
        REQUIRE(configuration.wifi.ssid.assign("house-wifi"));
        REQUIRE(configuration.wifi.password.assign("correct-horse"));
        configuration.deviceCredential.bytes.fill(0xA5U);
        return configuration;
    }
} // namespace

void QP::QF_onClockTick(void) {}
void QP::QF::onStartup(void) {}
void QP::QF::onCleanup(void) {}

extern "C" void Q_onAssert(char_t const *const module, int_t const location)
{
    std::cerr << "QP assertion in " << module << ':' << location << '\n';
    std::abort();
}

TEST_CASE("Valid configuration is activated on startup", "[system_ao][startup]")
{
    ConfigurationStoreMock store;
    store.enqueueRead(validConfiguration());
    Fixture fixture{store};

    fixture.advanceStartupLoad();

    REQUIRE(store.readCount == 1U);
    REQUIRE(store.writeCount == 0U);
    REQUIRE(fixture.publishedSignalCount(Signals::CONFIG_LOADED_SIG) == 1U);
    REQUIRE(fixture.display.screen == DisplayScreen::postSplash);
}

TEST_CASE("Startup config load is deferred by 1-tick timer", "[system_ao][startup]")
{
    ConfigurationStoreMock store;
    store.enqueueRead(validConfiguration());
    Fixture fixture{store};

    // Before first tick, readingConfig must not self-POST inside QActive::start().
    fixture.drainAll();
    REQUIRE(store.readCount == 0U);
    REQUIRE(fixture.hasArmedTimer());

    fixture.advanceStartupLoad();
    REQUIRE(store.readCount == 1U);
    REQUIRE(fixture.publishedSignalCount(Signals::CONFIG_LOADED_SIG) == 1U);
}

TEST_CASE("Missing configuration waits for provisioning and activates afterwards", "[system_ao][provisioning]")
{
    ConfigurationStoreMock store;
    store.enqueueRead(std::unexpected(ConfigReaderError::configurationNotFound));
    Fixture fixture{store};

    fixture.advanceStartupLoad();

    REQUIRE(store.readCount == 1U);
    REQUIRE(store.writeCount == 0U);
    REQUIRE(fixture.publishedSignalCount(Signals::CONFIG_LOADED_SIG) == 0U);
    REQUIRE(fixture.publishedSignalCount(Signals::DISPLAY_SHOW_FIRST_CONFIGURATION_SIG) == 1U);
    REQUIRE(fixture.publishedSignalCount(Signals::CONFIGURATION_MISSING_SIG) == 1U);
    REQUIRE(fixture.display.screen == DisplayScreen::firstConfiguration);

    store.enqueueRead(validConfiguration());
    fixture.dispatchToSystem(Signals::PROVISIONING_DONE_SIG);
    fixture.drainDisplayQueue();

    REQUIRE(fixture.publishedSignalCount(Signals::CONFIG_LOADED_SIG) == 1U);
    REQUIRE(fixture.display.screen == DisplayScreen::postSplash);
}

TEST_CASE("Storage read error raises critical fault and shows ERROR screen", "[system_ao][recovery]")
{
    ConfigurationStoreMock store;
    store.enqueueRead(std::unexpected(ConfigReaderError::storageError));
    Fixture fixture{store};

    fixture.advanceStartupLoad();

    REQUIRE(store.readCount == 1U);
    REQUIRE(store.writeCount == 0U);
    REQUIRE(fixture.publishedSignalCount(Signals::CONFIG_LOADED_SIG) == 0U);
    REQUIRE(fixture.publishedSignalCount(Signals::DISPLAY_SHOW_ERROR_SIG) == 1U);
    REQUIRE(fixture.display.screen == DisplayScreen::error);
    REQUIRE(fixture.hasArmedTimer());
}

TEST_CASE("Unrecoverable fault defers hardware reset until reboot grace timeout", "[system_ao][recovery]")
{
    ConfigurationStoreMock store;
    Fixture fixture{store};

    FaultRaisedEvt fault{};
    fault.sig = static_cast<QP::QSignal>(Signals::FAULT_RAISED_SIG);
    fault.severity = FaultSeverity::critical;
    fault.recoverable = false;

    fixture.systemAO.dispatch(&fault, 0U);
    fixture.drainSystemQueue();

    REQUIRE(fixture.hasArmedTimer());
    REQUIRE(fixture.restartMock.callCount == 0U);

    fixture.dispatchToSystem(Signals::RETRY_TIMEOUT_SIG);
    REQUIRE(fixture.restartMock.callCount == 1U);
}

TEST_CASE("Recoverable fault retries configuration load and recovers", "[system_ao][recovery]")
{
    ConfigurationStoreMock store;
    store.enqueueRead(std::unexpected(ConfigReaderError::storageError));
    store.enqueueRead(validConfiguration());
    Fixture fixture{store};

    fixture.advanceStartupLoad();
    REQUIRE(fixture.display.screen == DisplayScreen::error);

    fixture.dispatchToSystem(Signals::RETRY_TIMEOUT_SIG);
    fixture.advanceStartupLoad();

    REQUIRE(store.readCount == 2U);
    REQUIRE(fixture.publishedSignalCount(Signals::CONFIG_LOADED_SIG) == 1U);
    REQUIRE(fixture.display.screen == DisplayScreen::postSplash);
}

TEST_CASE("Configuration changes published by UI are persisted by SystemAO", "[system_ao][configuration]")
{
    ConfigurationStoreMock store;
    store.enqueueRead(validConfiguration(HomeScreen::mainMenu));
    Fixture fixture{store};

    fixture.advanceStartupLoad();
    fixture.tick(3000U);
    fixture.drainDisplayQueue();

    auto *const settings =
        Q_NEW(PreferencesEvt, static_cast<QP::QSignal>(Signals::CONFIG_CHANGED_SIG));
    settings->preferences.language = Language::polish;
    settings->preferences.screensaverScreen = ScreensaverScreen::sensors;
    settings->preferences.homeScreen = HomeScreen::sensors;
    QP::QF::PUBLISH(settings, &fixture.displayAO);
    fixture.drainAll();

    const auto storedConfiguration = store.storedConfiguration();
    REQUIRE(store.readCount == 1U);
    REQUIRE(store.writeCount == 1U);
    REQUIRE(storedConfiguration.has_value());
    REQUIRE(storedConfiguration->preferences.language == Language::polish);
    REQUIRE(storedConfiguration->preferences.screensaverScreen == ScreensaverScreen::sensors);
    REQUIRE(storedConfiguration->preferences.homeScreen == HomeScreen::sensors);
    REQUIRE(fixture.publishedSignalCount(Signals::CONFIG_LOADED_SIG) == 2U);
    REQUIRE(fixture.display.title == "MENU GLOWNE");
}

TEST_CASE("Configuration write failure shows ERROR and schedules recovery", "[system_ao][configuration][recovery]")
{
    ConfigurationStoreMock store;
    store.enqueueRead(validConfiguration());
    store.writeSucceeds = false;
    Fixture fixture{store};

    fixture.advanceStartupLoad();
    fixture.tick(3000U);
    fixture.drainDisplayQueue();

    auto *const settings =
        Q_NEW(PreferencesEvt, static_cast<QP::QSignal>(Signals::CONFIG_CHANGED_SIG));
    settings->preferences.language = Language::polish;
    settings->preferences.screensaverScreen = ScreensaverScreen::sensors;
    settings->preferences.homeScreen = HomeScreen::sensors;
    QP::QF::PUBLISH(settings, &fixture.displayAO);
    fixture.drainAll();

    REQUIRE(store.writeCount == 1U);
    REQUIRE(fixture.publishedSignalCount(Signals::CONFIG_LOADED_SIG) == 1U);
    REQUIRE(fixture.publishedSignalCount(Signals::DISPLAY_SHOW_ERROR_SIG) == 1U);
    REQUIRE(fixture.display.screen == DisplayScreen::error);
    REQUIRE(fixture.hasArmedTimer());
}

TEST_CASE("Recovery attempts are capped at three before hardware restart", "[system_ao][recovery]")
{
    ConfigurationStoreMock store;
    for (std::size_t attempt{0U}; attempt < 8U; ++attempt)
    {
        store.enqueueRead(std::unexpected(ConfigReaderError::storageError));
    }
    Fixture fixture{store};

    fixture.advanceStartupLoad();
    for (std::size_t retry{0U}; retry < 3U; ++retry)
    {
        fixture.dispatchToSystem(Signals::RETRY_TIMEOUT_SIG);
        fixture.advanceStartupLoad();
    }
    fixture.dispatchToSystem(Signals::RETRY_TIMEOUT_SIG);
    fixture.drainAll();

    REQUIRE(store.readCount == 4U);
    REQUIRE(fixture.publishedSignalCount(Signals::CONFIG_LOADED_SIG) == 0U);
    REQUIRE(fixture.restartMock.callCount == 1U);
}

TEST_CASE("Operational stability for 10s resets retry counter", "[system_ao][recovery]")
{
    ConfigurationStoreMock store;
    for (std::size_t failure{0U}; failure < 3U; ++failure)
    {
        store.enqueueRead(std::unexpected(ConfigReaderError::storageError));
    }
    store.enqueueRead(validConfiguration());
    Fixture fixture{store};

    fixture.advanceStartupLoad();
    for (std::size_t retry{0U}; retry < 3U; ++retry)
    {
        fixture.dispatchToSystem(Signals::RETRY_TIMEOUT_SIG);
        fixture.advanceStartupLoad();
    }
    REQUIRE(fixture.publishedSignalCount(Signals::CONFIG_LOADED_SIG) == 1U);

    fixture.tick(10000U);
    fixture.drainAll();

    FaultRaisedEvt fault{};
    fault.sig = static_cast<QP::QSignal>(Signals::FAULT_RAISED_SIG);
    fault.severity = FaultSeverity::critical;
    fault.recoverable = true;
    fixture.systemAO.dispatch(&fault, 0U);
    fixture.drainSystemQueue();
    fixture.tick(200U);
    fixture.drainSystemQueue();

    REQUIRE(fixture.restartMock.callCount == 0U);
}

TEST_CASE("DisplayAO firstConfiguration cannot be escaped with the buttons", "[display_ao][first_config]")
{
    ConfigurationStoreMock store;
    store.enqueueRead(std::unexpected(ConfigReaderError::configurationNotFound));
    Fixture fixture{store};

    fixture.advanceStartupLoad();
    REQUIRE(fixture.display.screen == DisplayScreen::firstConfiguration);

    fixture.input.press(InputEvent::back);
    fixture.input.press(InputEvent::select);
    fixture.drainDisplayQueue();

    REQUIRE(fixture.display.screen == DisplayScreen::firstConfiguration);
}

TEST_CASE("DisplayAO screensaver is not overwritten by CONFIG_LOADED_SIG", "[display_ao][screensaver]")
{
    ConfigurationStoreMock store;
    store.enqueueRead(validConfiguration(HomeScreen::mainMenu, ScreensaverScreen::tankLevel));
    Fixture fixture{store};

    fixture.advanceStartupLoad();
    fixture.tick(3000U);
    fixture.drainDisplayQueue();
    REQUIRE(fixture.display.screen == DisplayScreen::mainMenu);

    // Enter screensaver after 60s of inactivity.
    fixture.tick(60000U);
    fixture.drainDisplayQueue();
    REQUIRE(fixture.display.screen == DisplayScreen::tankLevel);

    // Receiving CONFIG_LOADED_SIG while in screensaver must keep screensaver active.
    auto *const evt =
        Q_NEW(PreferencesEvt, static_cast<QP::QSignal>(Signals::CONFIG_LOADED_SIG));
    evt->preferences.language = Language::polish;
    evt->preferences.screensaverScreen = ScreensaverScreen::tankLevel;
    evt->preferences.homeScreen = HomeScreen::mainMenu;
    QP::QF::PUBLISH(evt, &fixture.systemAO);
    fixture.drainDisplayQueue();

    REQUIRE(fixture.display.screen == DisplayScreen::tankLevel);
    REQUIRE(fixture.display.title == "POZIOM ZBIORNIKA");
}

TEST_CASE("Input only wakes the display from the screensaver", "[display_ao][screensaver][input]")
{
    ConfigurationStoreMock store;
    store.enqueueRead(validConfiguration(HomeScreen::mainMenu, ScreensaverScreen::tankLevel));
    Fixture fixture{store};
    fixture.advanceStartupLoad();
    fixture.tick(3000U);
    fixture.drainDisplayQueue();
    fixture.tick(60000U);
    fixture.drainDisplayQueue();
    REQUIRE(fixture.display.screen == DisplayScreen::tankLevel);

    // Select would open another screen if the menu handled it.
    fixture.input.press(InputEvent::select);
    fixture.drainDisplayQueue();
    REQUIRE(fixture.display.screen == DisplayScreen::mainMenu);
}

TEST_CASE("Input in the moment when the screensaver starts only wakes the display", "[display_ao][screensaver][input]")
{
    ConfigurationStoreMock store;
    store.enqueueRead(validConfiguration(HomeScreen::mainMenu, ScreensaverScreen::tankLevel));
    Fixture fixture{store};
    fixture.advanceStartupLoad();
    fixture.tick(3000U);
    fixture.drainDisplayQueue();
    fixture.tick(60000U);
    fixture.input.press(InputEvent::select); // Queued behind the screensaver timeout.
    fixture.drainDisplayQueue();
    REQUIRE(fixture.display.screen == DisplayScreen::mainMenu);
}

TEST_CASE("Input postpones the screensaver", "[display_ao][screensaver][input]")
{
    ConfigurationStoreMock store;
    store.enqueueRead(validConfiguration(HomeScreen::mainMenu, ScreensaverScreen::tankLevel));
    Fixture fixture{store};
    fixture.advanceStartupLoad();
    fixture.tick(3000U);
    fixture.drainDisplayQueue();

    fixture.tick(59000U);
    fixture.input.press(InputEvent::next);
    fixture.drainDisplayQueue();
    fixture.tick(59000U);
    fixture.drainDisplayQueue();
    REQUIRE(fixture.display.screen == DisplayScreen::mainMenu);
    fixture.tick(1000U);
    fixture.drainDisplayQueue();
    REQUIRE(fixture.display.screen == DisplayScreen::tankLevel);
}

TEST_CASE("Settings are changed with the knob and stored", "[display_ao][input][configuration]")
{
    ConfigurationStoreMock store;
    store.enqueueRead(validConfiguration(HomeScreen::mainMenu));
    Fixture fixture{store};
    fixture.advanceStartupLoad();
    fixture.tick(3000U);
    fixture.drainDisplayQueue();

    const auto press = [&fixture](InputEvent event)
    {
        fixture.input.press(event);
        fixture.drainAll();
        fixture.drainAll(); // The confirmation from SystemAO comes back to the display.
    };

    press(InputEvent::next); // Settings
    press(InputEvent::select);
    REQUIRE(fixture.display.screen == DisplayScreen::settings);
    press(InputEvent::next); // Language
    press(InputEvent::select);
    REQUIRE(fixture.display.screen == DisplayScreen::languageSettings);
    press(InputEvent::previous); // Wraps from English to Polish.
    press(InputEvent::select);

    REQUIRE(fixture.display.screen == DisplayScreen::settings);
    REQUIRE(fixture.display.title == "USTAWIENIA");
    REQUIRE(store.storedConfiguration()->preferences.language == Language::polish);
    press(InputEvent::back);
    REQUIRE(fixture.display.screen == DisplayScreen::mainMenu);
}

TEST_CASE("BACK in the main menu returns to the home screen", "[display_ao][input]")
{
    ConfigurationStoreMock store;
    store.enqueueRead(validConfiguration(HomeScreen::tankLevel));
    Fixture fixture{store};
    fixture.advanceStartupLoad();
    fixture.tick(3000U);
    fixture.drainDisplayQueue();
    REQUIRE(fixture.display.screen == DisplayScreen::tankLevel);

    fixture.input.press(InputEvent::back);
    fixture.drainDisplayQueue();
    REQUIRE(fixture.display.screen == DisplayScreen::mainMenu);
    fixture.input.press(InputEvent::back);
    fixture.drainDisplayQueue();
    REQUIRE(fixture.display.screen == DisplayScreen::tankLevel);
}

TEST_CASE("A fast knob cannot overflow the display queue", "[display_ao][input][robustness]")
{
    ConfigurationStoreMock store;
    store.enqueueRead(validConfiguration(HomeScreen::mainMenu));
    Fixture fixture{store};
    fixture.advanceStartupLoad();
    fixture.tick(3000U);
    fixture.drainDisplayQueue();

    for (std::size_t step = 0U; step < 100U; ++step)
    {
        fixture.input.press(InputEvent::next);
    }
    fixture.drainDisplayQueue();
    REQUIRE(fixture.display.screen == DisplayScreen::mainMenu);
}

TEST_CASE("Published SYSTEM_RESET_REQ_SIG triggers controlled reboot", "[system_ao][reset]")
{
    ConfigurationStoreMock store;
    store.enqueueRead(validConfiguration());
    Fixture fixture{store};

    fixture.advanceStartupLoad();

    auto *const resetEvt =
        Q_NEW(QP::QEvt, static_cast<QP::QSignal>(Signals::SYSTEM_RESET_REQ_SIG));
    QP::QF::PUBLISH(resetEvt, &fixture.displayAO);
    fixture.drainSystemQueue();

    REQUIRE(fixture.restartMock.callCount == 0U);
    fixture.tick(200U);
    fixture.drainSystemQueue();
    REQUIRE(fixture.restartMock.callCount == 1U);
}

TEST_CASE("Published FACTORY_RESET_REQ_SIG erases configuration and reboots", "[system_ao][reset]")
{
    ConfigurationStoreMock store;
    store.enqueueRead(validConfiguration());
    Fixture fixture{store};

    fixture.advanceStartupLoad();
    REQUIRE(store.storedConfiguration().has_value());

    auto *const resetEvt =
        Q_NEW(QP::QEvt, static_cast<QP::QSignal>(Signals::FACTORY_RESET_REQ_SIG));
    QP::QF::PUBLISH(resetEvt, &fixture.displayAO);
    fixture.drainSystemQueue();

    REQUIRE(store.eraseCount == 1U);
    REQUIRE_FALSE(store.storedConfiguration().has_value());
    REQUIRE(fixture.restartMock.callCount == 0U);

    fixture.tick(200U);
    fixture.drainSystemQueue();
    REQUIRE(fixture.restartMock.callCount == 1U);
}
