#pragma once

#include <cloud/device_api/BinaryPayloadCodec.hh>
#include <observability/logs/CaptureSink.hh>
#include <observability/logs/Emitter.hh>
#include <observability/logs/LevelControl.hh>
#include <runtime/actors/messaging/Priority.hh>
#include <runtime/actors/messaging/Signals.hh>
#include <runtime/application/app/App.hh>
#include <runtime/application/system_orchestrator/SystemOrchestrator.hh>
#include <sct/VirtualClock.hh>
#include <sct/VirtualDevices.hh>

#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

#include <qpcpp.hpp>

namespace sct
{
    // Pieces of the log pipeline that are platform code on the device.
    struct LogForwarder
    {
        observability::logs::LogEmitter target;

        void write(observability::logs::LogRecord const &record) noexcept
        {
            target(record);
        }
    };

    struct LogClock
    {
        VirtualClock const &clock;

        [[nodiscard]] std::uint64_t nowUs() const noexcept
        {
            return static_cast<std::uint64_t>(std::chrono::microseconds{clock.now()}.count());
        }
    };

    struct SingleThread
    {
        [[nodiscard]] std::uint32_t enter() noexcept
        {
            return 0U;
        }
        void exit(std::uint32_t) noexcept {}
    };

    // The complete device: the production App and SystemOrchestrator on virtual hardware, with a
    // virtual phone and server. Only main.cc and platforms/ are replaced.
    // QP keeps process-wide state, so create exactly one World per process.
    class World final
    {
    public:
        explicit World(
            std::optional<configuration::settings::Configuration> storedConfiguration = std::nullopt,
            observability::logs::LogEmitter logEmitter = {},
            std::string_view defaultServerUrl = DEFAULT_SERVER_URL)
            : wifi{clock},
              backend{clock, wifi},
              logForwarder_{logEmitter},
              logClock_{clock},
              logSink_{logForwarder_, logClock_, logLock_},
              orchestrator_{
                  storage,
                  display,
                  input,
                  restart,
                  runtime::application::ConnectivityPorts{
                      .wifi = wifi,
                      .provisioningTransport = phone,
                      .entropy = entropy_,
                      .https = backend,
                      .codec = codec_,
                      .deviceId = makeDeviceId(),
                      .defaultServerUrl = makeServerUrl(defaultServerUrl),
                      .logSource = &logSink_},
                  observability::logs::LogEmitter::bind(logSink_, logLevel)},
              app_{orchestrator_, observability::logs::LogEmitter::bind(logSink_, logLevel)}
        {
            storage.stored = storedConfiguration;
            // Starts all actors and returns, as on the device; from here on step() is the scheduler.
            app_.run();
        }

        World(World const &) = delete;
        World &operator=(World const &) = delete;
        World(World &&) = delete;
        World &operator=(World &&) = delete;

        void run(std::chrono::milliseconds duration)
        {
            const auto end = clock.now() + duration;
            while (clock.now() < end)
            {
                step();
            }
        }

        // Runs until the condition holds; returns false when the time limit expires first.
        template <std::predicate Condition>
        [[nodiscard]] bool runUntil(Condition condition, std::chrono::milliseconds limit)
        {
            const auto end = clock.now() + limit;
            while (!condition())
            {
                if (clock.now() >= end)
                {
                    return false;
                }
                step();
            }
            return true;
        }

        // The user reads the passkey from the device screen and types it on the phone.
        [[nodiscard]] bool pairPhone()
        {
            using namespace std::chrono_literals;
            using connectivity::provisioning::ProvisioningPhase;
            return runUntil([this] { return phone.advertising() && display.secondLine.size() == 6U; }, 15s) &&
                   phone.pair(display.secondLine) &&
                   runUntil(
                       [this] { return phone.lastStatus().phase == ProvisioningPhase::awaitingCredentials; },
                       1s);
        }

        void requestReconfiguration()
        {
            static QP::QEvt const request{runtime::actors::Signals::RECONFIGURE_REQ_SIG, 0U, 0U};
            constexpr auto SYSTEM_AO =
                std::to_underlying(runtime::actors::ActiveObjectPriority::system);
            QP::QF::active_[SYSTEM_AO]->POST(&request, nullptr);
        }

        VirtualClock clock{};
        VirtualDisplay display{};
        VirtualInput input{};
        VirtualStorage storage{};
        VirtualRestart restart{};
        VirtualWiFi wifi;
        VirtualPhone phone{};
        VirtualBackend backend;
        observability::logs::LevelControl logLevel{};

        static constexpr std::string_view DEVICE_ID = "cesspool-sct";
        static constexpr std::string_view DEFAULT_SERVER_URL = "https://default.example";

    private:
        [[nodiscard]] static device::identity::DeviceId makeDeviceId()
        {
            device::identity::DeviceId id{};
            (void)id.assign(DEVICE_ID);
            return id;
        }

        [[nodiscard]] static configuration::settings::ServerUrl makeServerUrl(std::string_view text)
        {
            configuration::settings::ServerUrl url{};
            (void)url.assign(text);
            return url;
        }

        void step()
        {
            clock.advanceOneMillisecond();
            drain();
            QP::QF::tickX_(0U);
            drain();
        }

        // Mirrors the target scheduler: always run the highest-priority ready actor.
        void drain()
        {
            while (dispatchOne())
            {
            }
        }

        [[nodiscard]] bool dispatchOne()
        {
            for (std::size_t priority = QF_MAX_ACTIVE; priority > 0U; --priority)
            {
                auto *const actor = QP::QF::active_[priority];
                if (actor == nullptr)
                {
                    continue;
                }
                if (auto const *const event = actor->m_eQueue.get(0U); event != nullptr)
                {
                    actor->dispatch(event, 0U);
                    QP::QF::gc(event);
                    return true;
                }
            }
            return false;
        }

        VirtualEntropy entropy_{};
        cloud::device_api::BinaryPayloadCodec codec_{};
        LogForwarder logForwarder_;
        LogClock logClock_;
        SingleThread logLock_{};
        // Same capacity as on the ESP32.
        observability::logs::CaptureSink<LogForwarder, LogClock, SingleThread, 32U> logSink_;

        runtime::application::SystemOrchestrator orchestrator_;
        runtime::application::App app_;
    };
} // namespace sct
