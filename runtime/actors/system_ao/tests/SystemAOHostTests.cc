#include <catch2/catch_test_macros.hpp>

#include <configuration/configuration/ConfigurationCodec.hh>
#include <observability/logs/Logger.hh>
#include <observability/logs/RingSink.hh>
#include <observability/logs/Scopes.hh>
#include <runtime/actors/display_ao/DisplayAO.hh>
#include <runtime/actors/system_ao/SystemAO.hh>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <iostream>
#include <optional>
#include <span>
#include <string_view>

namespace
{
    using configuration::Configuration;
    using configuration::HomeScreen;
    using configuration::Language;
    using configuration::ScreensaverScreen;
    using configuration::interface::ConfigReaderError;
    using configuration::interface::ConfigWriterError;
    using human_machine_interface::interface::DisplayContent;
    using human_machine_interface::interface::DisplayInput;
    using human_machine_interface::interface::DisplayScreen;
    using runtime::actors::ConfigurationSettingsEvt;
    using runtime::actors::FaultRaisedEvt;
    using runtime::actors::FaultSeverity;
    using runtime::actors::Signals;

    class DisplayMock final : public human_machine_interface::interface::Display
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

        DisplayInput readInput() override
        {
            if (queuedInputs.empty())
            {
                return DisplayInput::NONE;
            }
            const auto input = queuedInputs.front();
            queuedInputs.pop_front();
            return input;
        }

        void pushInput(DisplayInput input)
        {
            queuedInputs.push_back(input);
        }

        DisplayScreen screen{DisplayScreen::SPLASH};
        std::string_view title{};
        std::size_t renderCount{0U};
        std::deque<DisplayInput> queuedInputs{};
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
            if (!configuration::isValid(configuration))
            {
                return std::unexpected(ConfigWriterError::INVALID_ARGUMENT);
            }
            if (!writeSucceeds)
            {
                return std::unexpected(ConfigWriterError::STORAGE_ERROR);
            }
            storedConfiguration_ = configuration;
            return {};
        }

        std::expected<void, ConfigWriterError> eraseConfiguration() override
        {
            ++eraseCount;
            if (!writeSucceeds)
            {
                return std::unexpected(ConfigWriterError::STORAGE_ERROR);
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

    class SystemRestartMock final : public runtime::actors::common::interface::SystemRestart
    {
    public:
        void restart() noexcept override
        {
            ++callCount;
        }

        std::size_t callCount{0U};
    };

    class EntropyMock final : public connectivity::interface::EntropySource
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
            : displayAO(display),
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
        runtime::actors::DisplayAO displayAO;
        ObserverAO observerAO{};
        SystemRestartMock restartMock{};
        EntropyMock entropyMock{};
        runtime::actors::SystemAO systemAO;
    };

    Configuration validConfiguration(
        HomeScreen homeScreen = HomeScreen::tank_level,
        ScreensaverScreen screensaver = ScreensaverScreen::disabled,
        Language language = Language::english)
    {
        Configuration configuration{};
        configuration.language = language;
        configuration.screensaverScreen = screensaver;
        configuration.homeScreen = homeScreen;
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
    REQUIRE(fixture.display.screen == DisplayScreen::POST_SPLASH);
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
    store.enqueueRead(std::unexpected(ConfigReaderError::CONFIGURATION_NOT_FOUND));
    Fixture fixture{store};

    fixture.advanceStartupLoad();

    REQUIRE(store.readCount == 1U);
    REQUIRE(store.writeCount == 0U);
    REQUIRE(fixture.publishedSignalCount(Signals::CONFIG_LOADED_SIG) == 0U);
    REQUIRE(fixture.publishedSignalCount(Signals::DISPLAY_SHOW_FIRST_CONFIGURATION_SIG) == 1U);
    REQUIRE(fixture.publishedSignalCount(Signals::CONFIGURATION_MISSING_SIG) == 1U);
    REQUIRE(fixture.display.screen == DisplayScreen::FIRST_CONFIGURATION);

    store.enqueueRead(validConfiguration());
    fixture.dispatchToSystem(Signals::PROVISIONING_DONE_SIG);
    fixture.drainDisplayQueue();

    REQUIRE(fixture.publishedSignalCount(Signals::CONFIG_LOADED_SIG) == 1U);
    REQUIRE(fixture.display.screen == DisplayScreen::POST_SPLASH);
}

TEST_CASE("Storage read error raises critical fault and shows ERROR screen", "[system_ao][recovery]")
{
    ConfigurationStoreMock store;
    store.enqueueRead(std::unexpected(ConfigReaderError::STORAGE_ERROR));
    Fixture fixture{store};

    fixture.advanceStartupLoad();

    REQUIRE(store.readCount == 1U);
    REQUIRE(store.writeCount == 0U);
    REQUIRE(fixture.publishedSignalCount(Signals::CONFIG_LOADED_SIG) == 0U);
    REQUIRE(fixture.publishedSignalCount(Signals::DISPLAY_SHOW_ERROR_SIG) == 1U);
    REQUIRE(fixture.display.screen == DisplayScreen::ERROR);
    REQUIRE(fixture.hasArmedTimer());
}

TEST_CASE("Unrecoverable fault defers hardware reset until reboot grace timeout", "[system_ao][recovery]")
{
    ConfigurationStoreMock store;
    Fixture fixture{store};

    FaultRaisedEvt fault{};
    fault.sig = static_cast<QP::QSignal>(Signals::FAULT_RAISED_SIG);
    fault.severity = FaultSeverity::Critical;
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
    store.enqueueRead(std::unexpected(ConfigReaderError::STORAGE_ERROR));
    store.enqueueRead(validConfiguration());
    Fixture fixture{store};

    fixture.advanceStartupLoad();
    REQUIRE(fixture.display.screen == DisplayScreen::ERROR);

    fixture.dispatchToSystem(Signals::RETRY_TIMEOUT_SIG);
    fixture.advanceStartupLoad();

    REQUIRE(store.readCount == 2U);
    REQUIRE(fixture.publishedSignalCount(Signals::CONFIG_LOADED_SIG) == 1U);
    REQUIRE(fixture.display.screen == DisplayScreen::POST_SPLASH);
}

TEST_CASE("Configuration changes published by UI are persisted by SystemAO", "[system_ao][configuration]")
{
    ConfigurationStoreMock store;
    store.enqueueRead(validConfiguration(HomeScreen::main_menu));
    Fixture fixture{store};

    fixture.advanceStartupLoad();
    fixture.tick(3000U);
    fixture.drainDisplayQueue();

    auto *const settings =
        Q_NEW(ConfigurationSettingsEvt, static_cast<QP::QSignal>(Signals::CONFIG_CHANGED_SIG));
    settings->language = Language::polish;
    settings->screensaverScreen = ScreensaverScreen::sensors;
    settings->homeScreen = HomeScreen::sensors;
    QP::QF::PUBLISH(settings, &fixture.displayAO);
    fixture.drainAll();

    const auto storedConfiguration = store.storedConfiguration();
    REQUIRE(store.readCount == 1U);
    REQUIRE(store.writeCount == 1U);
    REQUIRE(storedConfiguration.has_value());
    REQUIRE(storedConfiguration->language == Language::polish);
    REQUIRE(storedConfiguration->screensaverScreen == ScreensaverScreen::sensors);
    REQUIRE(storedConfiguration->homeScreen == HomeScreen::sensors);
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
        Q_NEW(ConfigurationSettingsEvt, static_cast<QP::QSignal>(Signals::CONFIG_CHANGED_SIG));
    settings->language = Language::polish;
    settings->screensaverScreen = ScreensaverScreen::sensors;
    settings->homeScreen = HomeScreen::sensors;
    QP::QF::PUBLISH(settings, &fixture.displayAO);
    fixture.drainAll();

    REQUIRE(store.writeCount == 1U);
    REQUIRE(fixture.publishedSignalCount(Signals::CONFIG_LOADED_SIG) == 1U);
    REQUIRE(fixture.publishedSignalCount(Signals::DISPLAY_SHOW_ERROR_SIG) == 1U);
    REQUIRE(fixture.display.screen == DisplayScreen::ERROR);
    REQUIRE(fixture.hasArmedTimer());
}

TEST_CASE("Recovery attempts are capped at three before hardware restart", "[system_ao][recovery]")
{
    ConfigurationStoreMock store;
    for (std::size_t attempt{0U}; attempt < 8U; ++attempt)
    {
        store.enqueueRead(std::unexpected(ConfigReaderError::STORAGE_ERROR));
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
        store.enqueueRead(std::unexpected(ConfigReaderError::STORAGE_ERROR));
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
    fault.severity = FaultSeverity::Critical;
    fault.recoverable = true;
    fixture.systemAO.dispatch(&fault, 0U);
    fixture.drainSystemQueue();
    fixture.tick(200U);
    fixture.drainSystemQueue();

    REQUIRE(fixture.restartMock.callCount == 0U);
}

TEST_CASE("DisplayAO firstConfiguration cannot be escaped via BACK or HOME", "[display_ao][first_config]")
{
    ConfigurationStoreMock store;
    store.enqueueRead(std::unexpected(ConfigReaderError::CONFIGURATION_NOT_FOUND));
    Fixture fixture{store};

    fixture.advanceStartupLoad();
    REQUIRE(fixture.display.screen == DisplayScreen::FIRST_CONFIGURATION);

    fixture.display.pushInput(DisplayInput::BACK);
    fixture.display.pushInput(DisplayInput::HOME);
    fixture.tick(50U);
    fixture.drainDisplayQueue();

    REQUIRE(fixture.display.screen == DisplayScreen::FIRST_CONFIGURATION);
}

TEST_CASE("DisplayAO screensaver is not overwritten by CONFIG_LOADED_SIG", "[display_ao][screensaver]")
{
    ConfigurationStoreMock store;
    store.enqueueRead(validConfiguration(HomeScreen::main_menu, ScreensaverScreen::tank_level));
    Fixture fixture{store};

    fixture.advanceStartupLoad();
    fixture.tick(3000U);
    fixture.drainDisplayQueue();
    REQUIRE(fixture.display.screen == DisplayScreen::MAIN_MENU);

    // Enter screensaver after 60s of inactivity.
    fixture.tick(60000U);
    fixture.drainDisplayQueue();
    REQUIRE(fixture.display.screen == DisplayScreen::TANK_LEVEL);

    // Receiving CONFIG_LOADED_SIG while in screensaver must keep screensaver active.
    auto *const evt =
        Q_NEW(ConfigurationSettingsEvt, static_cast<QP::QSignal>(Signals::CONFIG_LOADED_SIG));
    evt->language = Language::polish;
    evt->screensaverScreen = ScreensaverScreen::tank_level;
    evt->homeScreen = HomeScreen::main_menu;
    QP::QF::PUBLISH(evt, &fixture.systemAO);
    fixture.drainDisplayQueue();

    REQUIRE(fixture.display.screen == DisplayScreen::TANK_LEVEL);
    REQUIRE(fixture.display.title == "POZIOM ZBIORNIKA");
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

TEST_CASE("FixedString enforces capacity and Configuration::isValid validates enums", "[configuration][unit]")
{
    configuration::FixedString<8U> value{};
    REQUIRE(value.empty());
    REQUIRE(value.assign("12345678"));
    REQUIRE(value.size() == 8U);
    REQUIRE(value.view() == "12345678");
    REQUIRE_FALSE(value.assign("123456789"));
    REQUIRE(value.view() == "12345678");

    Configuration cfg{};
    REQUIRE(configuration::isValid(cfg));
    cfg.language = Language::count;
    REQUIRE_FALSE(configuration::isValid(cfg));
}

TEST_CASE("ConfigurationCodec encodes, decodes, and rejects corrupted blobs", "[configuration][codec][unit]")
{
    const auto original = validConfiguration(
        HomeScreen::sensors,
        ScreensaverScreen::tank_level,
        Language::polish);

    const auto encoded = configuration::codec::encode(original);
    REQUIRE(encoded.has_value());

    const auto decoded = configuration::codec::decode(encoded.value());
    REQUIRE(decoded.has_value());
    REQUIRE(decoded->language == Language::polish);
    REQUIRE(decoded->screensaverScreen == ScreensaverScreen::tank_level);
    REQUIRE(decoded->homeScreen == HomeScreen::sensors);
    REQUIRE(decoded->wifi.ssid == original.wifi.ssid);
    REQUIRE(decoded->wifi.password == original.wifi.password);

    // Corrupted payload must fail CRC32 validation.
    auto corrupted = encoded.value();
    corrupted.payload.ssid[0U] ^= static_cast<char>(0xFFU);
    const auto corruptedResult = configuration::codec::decode(corrupted);
    REQUIRE_FALSE(corruptedResult.has_value());
    REQUIRE(corruptedResult.error() == ConfigReaderError::INVALID_FORMAT);

    // Truncated byte span must be rejected.
    std::array<std::byte, 4U> truncated{};
    const auto truncatedResult = configuration::codec::decode(truncated);
    REQUIRE_FALSE(truncatedResult.has_value());
    REQUIRE(truncatedResult.error() == ConfigReaderError::INVALID_FORMAT);
}

TEST_CASE("ConfigurationCodec stores the server address and validates it", "[configuration][codec][unit]")
{
    auto original = validConfiguration();
    REQUIRE(original.serverUrl.assign("https://my.server"));
    const auto encoded = configuration::codec::encode(original);
    REQUIRE(encoded.has_value());
    const auto decoded = configuration::codec::decode(encoded.value());
    REQUIRE(decoded.has_value());
    REQUIRE(decoded->serverUrl == original.serverUrl);
    REQUIRE(decoded->deviceCredential == original.deviceCredential);

    REQUIRE(original.serverUrl.assign("http://my.server"));
    REQUIRE(configuration::codec::encode(original).error() == ConfigWriterError::INVALID_ARGUMENT);
}

TEST_CASE("ConfigurationCodec migrates schema 5 records", "[configuration][codec][unit]")
{
    namespace codec = configuration::codec;

    // Rebuild a schema 5 record: same prefix, version 5, CRC right after the password.
    const auto original = validConfiguration(HomeScreen::sensors, ScreensaverScreen::sensors, Language::polish);
    auto current = codec::encode(original).value();
    current.payload.schemaVersion = codec::LEGACY_SCHEMA_VERSION_5;
    const auto bytes = std::bit_cast<std::array<std::byte, sizeof(codec::PersistedConfigurationBlob)>>(current);

    std::array<std::byte, codec::LEGACY_BLOB_SIZE_5> legacy{};
    std::copy_n(bytes.begin(), codec::LEGACY_PAYLOAD_SIZE_5, legacy.begin());
    const auto crc = std::bit_cast<std::array<std::byte, sizeof(std::uint32_t)>>(
        codec::computeCrc32(std::span{legacy}.first(codec::LEGACY_PAYLOAD_SIZE_5)));
    std::copy(crc.begin(), crc.end(), legacy.begin() + codec::LEGACY_PAYLOAD_SIZE_5);

    const auto migrated = codec::decode(legacy);
    REQUIRE(migrated.has_value());
    REQUIRE(migrated->wifi.ssid == original.wifi.ssid);
    REQUIRE(migrated->wifi.password == original.wifi.password);
    REQUIRE(migrated->language == Language::polish);
    REQUIRE(migrated->homeScreen == HomeScreen::sensors);
    REQUIRE(migrated->serverUrl.empty());
    REQUIRE(migrated->deviceCredential.empty());

    legacy[20U] ^= std::byte{0x01U};
    REQUIRE_FALSE(codec::decode(legacy).has_value());
}

TEST_CASE("OpenTelemetry RingSink and Logger record trace-correlated entries with drop tracking", "[observability][unit]")
{
    struct FakeClock final
    {
        std::uint64_t nowUs() const noexcept { return 42000U; }
    };
    struct NoOpCriticalSection final
    {
        std::uint32_t enter() noexcept { return 0U; }
        void exit(std::uint32_t) noexcept {}
    };

    FakeClock clock{};
    NoOpCriticalSection cs{};
    observability::logs::RingSink<FakeClock, NoOpCriticalSection, 3U> sink{clock, cs};

    observability::logs::TraceContext trace{};
    trace.traceId[0U] = 0xABU;
    trace.spanId[0U] = 0xCDU;
    trace.flags = 1U;

    const auto logger = observability::logs::Logger(
                            observability::logs::scopes::SYSTEM_AO,
                            observability::logs::LogEmitter::bind(sink))
                            .withTrace(trace);

    logger.info("Fault code={} attempt={}", 4099U, 1U);
    logger.warn("Second record");
    // RingSink<..., 3> holds N - 1 == 2 records; third write must be dropped and counted.
    logger.error("Overflow record");

    REQUIRE(sink.takeDropped() == 1U);

    const auto first = sink.pop();
    REQUIRE(first.has_value());
    REQUIRE(first->timestampUs == 42000U);
    REQUIRE(observability::logs::otelSeverityNumber(first->severity) == 9U);
    REQUIRE(first->moduleId == observability::logs::scopes::SYSTEM_AO.id);
    REQUIRE(first->trace.traceId[0U] == 0xABU);
    REQUIRE(first->trace.spanId[0U] == 0xCDU);

    std::array<char, 128U> rendered{};
    (void)observability::logs::renderMessage(*first, rendered);
    REQUIRE(std::string_view{rendered.data()} == "Fault code=4099 attempt=1");

    const auto second = sink.pop();
    REQUIRE(second.has_value());
    REQUIRE(observability::logs::otelSeverityNumber(second->severity) == 13U);
    REQUIRE_FALSE(sink.pop().has_value());
}
