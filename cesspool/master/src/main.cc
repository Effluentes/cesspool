#include <cloud/configuration_sync/BinaryPayloadCodec.hh>
#include <cloud/configuration_sync/DeviceIdentity.hh>
#include <esp32/cloud/EspHttpsClient.hh>
#include <esp32/configuration/configuration/ConfigurationStore/ConfigurationStore.hh>
#include <esp32/connectivity/WiFiStation.hh>
#include <esp32/device/CrashRecord.hh>
#include <esp32/device/HardwareAddress.hh>
#include <esp32/device/SystemRestart.hh>
#include <esp32/human_machine_interface/display/Display.hh>
#include <esp32/human_machine_interface/input/EncoderAndButtons.hh>
#include <esp32/observability/ConsoleSink.hh>
#include <esp32/observability/CriticalSection.hh>
#include <esp32/observability/LogSink.hh>
#include <esp32/observability/MonotonicClock.hh>
#include <esp32/security/SecureEntropy.hh>
#include <observability/logs/Logger.hh>
#include <observability/logs/Scopes.hh>
#include <runtime/composite_root/app/App.hh>
#include <runtime/composite_root/system_orchestrator/SystemOrchestrator.hh>

#include <string_view>

#include <sdkconfig.h>

#ifdef CESSPOOL_ACTOR_WATCHDOG
#include <master/ActorWatchdog.hh>
#endif
#ifdef CESSPOOL_BOOT_HEALTH
#include <master/StartupProbe.hh>
#endif

#ifdef CONFIG_CESSPOOL_SIMULATOR
#include <esp32/connectivity/SimulatedProvisioningTransport.hh>
#else
#include <esp32/connectivity/BleProvisioningTransport.hh>
#endif

namespace
{
    configuration::ServerUrl defaultServerUrl()
    {
        constexpr std::string_view URL = CONFIG_CESSPOOL_SERVER_URL;
        static_assert(
            URL.empty() || configuration::isValidServerUrl(URL),
            "CONFIG_CESSPOOL_SERVER_URL must look like https://host[:port][/path]");
        configuration::ServerUrl url{};
        (void)url.assign(URL);
        return url;
    }
} // namespace

extern "C" void app_main()
{
    static esp32::observability::MonotonicClock monotonicClock;
    static esp32::observability::ConsoleSink consoleSink(monotonicClock);
    static esp32::observability::CriticalSection logLock;
    static esp32::observability::LogSink logSink(consoleSink, monotonicClock, logLock);
    static observability::logs::LevelControl logLevel;
    const auto logEmitter = observability::logs::LogEmitter::bind(logSink, logLevel);

    const observability::logs::Logger bootLogger(observability::logs::scopes::BOOT, logEmitter);
    bootLogger.info("Starting Cesspool application");
    esp32::device::reportPreviousCrash(bootLogger);

    static esp32::configuration::ConfigurationStore configurationStore(logEmitter);
#ifdef CESSPOOL_BOOT_HEALTH
    static esp32::device::BootHealth health(bootLogger);
    static master::StartupProbe probe(health);
    health.start();
    auto &display = probe;
    auto &input = probe;
#else
    static esp32::human_machine_interface::Display display;
    static esp32::human_machine_interface::EncoderAndButtons input;
#endif
    static esp32::device::SystemRestart systemRestart;

    // Must be seeded before any radio is switched on.
    static esp32::security::SecureEntropy entropy;
    entropy.init();

    static const auto deviceId = cloud::makeDeviceId(esp32::device::readHardwareAddress());
    static esp32::connectivity::WiFiStation wifi(logEmitter);
#ifdef CONFIG_CESSPOOL_SIMULATOR
    bootLogger.warn("SIMULATOR BUILD: pairing is disabled, do not use on a device");
    static esp32::connectivity::SimulatedProvisioningTransport provisioningTransport(logEmitter);
#else
    static esp32::connectivity::BleProvisioningTransport provisioningTransport(deviceId.view(), logEmitter);
#endif
    static esp32::cloud::EspHttpsClient https(logEmitter);
    static const cloud::BinaryPayloadCodec codec;
    static runtime::composite_root::SystemOrchestrator orchestrator(
        configurationStore,
        display,
        input,
        systemRestart,
        runtime::composite_root::ConnectivityPorts{
            .wifi = wifi,
            .provisioningTransport = provisioningTransport,
            .entropy = entropy,
            .https = https,
            .codec = codec,
            .deviceId = deviceId,
            .defaultServerUrl = defaultServerUrl(),
            .logSource = &logSink},
        logEmitter);
    static runtime::composite_root::App app(orchestrator, logEmitter);
#ifdef CESSPOOL_ACTOR_WATCHDOG
    app.run(&master::startActorWatchdog);
#else
    app.run();
#endif
}
