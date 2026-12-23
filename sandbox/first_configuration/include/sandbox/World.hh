#pragma once

#include <cloud/configuration_sync/BinaryPayloadCodec.hh>
#include <runtime/actors/cloud_sync_ao/CloudSyncAO.hh>
#include <runtime/actors/common/Events.hh>
#include <runtime/actors/common/Priority.hh>
#include <runtime/actors/common/Signals.hh>
#include <runtime/actors/display_ao/DisplayAO.hh>
#include <runtime/actors/provisioning_ao/ProvisioningAO.hh>
#include <runtime/actors/system_ao/SystemAO.hh>
#include <runtime/actors/wifi_ao/WiFiAO.hh>
#include <sandbox/VirtualClock.hh>
#include <sandbox/VirtualDevices.hh>

#include <array>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <optional>
#include <pthread.h>
#include <qpcpp.hpp>
#include <string_view>
#include <utility>

namespace sandbox
{
    // The complete device: production actors wired to virtual hardware, phone and server.
    // QP keeps process-wide state, so create exactly one World per process.
    class World final
    {
    public:
        explicit World(
            std::optional<configuration::Configuration> storedConfiguration = std::nullopt,
            observability::logs::LogEmitter logEmitter = {},
            std::string_view defaultServerUrl = DEFAULT_SERVER_URL)
            : wifi{clock},
              backend{clock, wifi},
              displayAO_{display, logEmitter},
              wifiAO_{wifi, entropy_, logEmitter},
              provisioningAO_{wifiAO_, phone, entropy_, logEmitter},
              cloudSyncAO_{backend, codec_, entropy_, makeDeviceId(), makeServerUrl(defaultServerUrl), logEmitter},
              systemAO_{provisioningAO_, wifiAO_, storage, restart, entropy_, logEmitter}
        {
            using runtime::actors::ActiveObjectPriority;

            storage.stored = storedConfiguration;

            QP::QF::init();
            QP::QF::psInit(subscriptions_.data(), static_cast<::enum_t>(subscriptions_.size()));
            QP::QF::poolInit(smallPool_.data(), sizeof(smallPool_), sizeof(smallPool_.front()));
            QP::QF::poolInit(mediumPool_.data(), sizeof(mediumPool_), sizeof(mediumPool_.front()));

            attach(displayAO_, displayQueue_, ActiveObjectPriority::DISPLAY_AO_PRIORITY);
            attach(cloudSyncAO_, cloudSyncQueue_, ActiveObjectPriority::CLOUD_SYNC_AO_PRIORITY);
            attach(wifiAO_, wifiQueue_, ActiveObjectPriority::NETWORK_AO_PRIORITY);
            attach(provisioningAO_, provisioningQueue_, ActiveObjectPriority::PROVISIONING_AO_PRIORITY);
            attach(systemAO_, systemQueue_, ActiveObjectPriority::SYSTEM_AO_PRIORITY);
            for (auto *const actor : actorsByPriority())
            {
                actor->init(0U);
            }
        }

        ~World()
        {
            QP::QF::init();
            for (auto *const actor : actorsByPriority())
            {
                pthread_cond_destroy(&actor->m_osObject);
            }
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
            systemAO_.POST(&request, nullptr);
        }

        VirtualClock clock{};
        VirtualDisplay display{};
        VirtualStorage storage{};
        VirtualRestart restart{};
        VirtualWiFi wifi;
        VirtualPhone phone{};
        VirtualBackend backend;

        static constexpr std::string_view DEVICE_ID = "cesspool-sandbox";
        static constexpr std::string_view DEFAULT_SERVER_URL = "https://default.example";

    private:
        [[nodiscard]] static cloud::DeviceId makeDeviceId()
        {
            cloud::DeviceId id{};
            (void)id.assign(DEVICE_ID);
            return id;
        }

        [[nodiscard]] static configuration::ServerUrl makeServerUrl(std::string_view text)
        {
            configuration::ServerUrl url{};
            (void)url.assign(text);
            return url;
        }

        template <std::size_t Capacity>
        static void attach(
            QP::QActive &actor,
            std::array<QP::QEvt const *, Capacity> &queue,
            runtime::actors::ActiveObjectPriority priority)
        {
            actor.m_eQueue.init(queue.data(), queue.size());
            actor.setPrio(std::to_underlying(priority));
            QP::QF::add_(&actor);
            pthread_cond_init(&actor.m_osObject, nullptr);
        }

        [[nodiscard]] std::array<QP::QActive *, 5U> actorsByPriority() noexcept
        {
            return {&systemAO_, &provisioningAO_, &wifiAO_, &cloudSyncAO_, &displayAO_};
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
            for (auto *const actor : actorsByPriority())
            {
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
        cloud::BinaryPayloadCodec codec_{};

        // Same capacities as App and SystemOrchestrator, so overflows show up here first.
        std::array<QP::QSubscrList, runtime::actors::Signals::MAX_SIG> subscriptions_{};
        alignas(void *) std::array<QP::QEvt, 32U> smallPool_{};
        alignas(void *) std::array<runtime::actors::LargestEvt, 16U> mediumPool_{};
        std::array<QP::QEvt const *, 10U> displayQueue_{};
        std::array<QP::QEvt const *, 8U> cloudSyncQueue_{};
        std::array<QP::QEvt const *, 8U> wifiQueue_{};
        std::array<QP::QEvt const *, 10U> provisioningQueue_{};
        std::array<QP::QEvt const *, 10U> systemQueue_{};

        runtime::actors::DisplayAO displayAO_;
        runtime::actors::WiFiAO wifiAO_;
        runtime::actors::ProvisioningAO provisioningAO_;
        runtime::actors::CloudSyncAO cloudSyncAO_;
        runtime::actors::SystemAO systemAO_;
    };
} // namespace sandbox
