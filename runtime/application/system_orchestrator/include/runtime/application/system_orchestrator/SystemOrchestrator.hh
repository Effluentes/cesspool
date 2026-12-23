#pragma once

#include <cloud/device_api/Messages.hh>
#include <cloud/device_api/interface/HttpsClient.hh>
#include <cloud/device_api/interface/PayloadCodec.hh>
#include <configuration/settings/interface/ConfigurationStore.hh>
#include <connectivity/provisioning/interface/ProvisioningTransport.hh>
#include <connectivity/wifi/interface/WiFi.hh>
#include <human_machine_interface/input/interface/InputDevice.hh>
#include <runtime/actors/cloud_sync_ao/CloudSyncAO.hh>
#include <runtime/actors/display_ao/DisplayAO.hh>
#include <runtime/actors/messaging/Priority.hh>
#include <runtime/actors/messaging/ProgressSignal.hh>
#include <runtime/actors/messaging/Signals.hh>
#include <runtime/actors/provisioning_ao/ProvisioningAO.hh>
#include <runtime/actors/system_ao/SystemAO.hh>
#include <runtime/actors/wifi_ao/WiFiAO.hh>
#include <runtime/application/system_orchestrator/SystemOrchestratorErrorStatus.hh>
#include <security/entropy/interface/EntropySource.hh>

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <utility>

namespace runtime::application
{
    namespace detail
    {
        template <typename T>
        concept ActiveObjectType = std::derived_from<T, QP::QActive>;

        template <actors::ActiveObjectPriority... Priorities>
        [[nodiscard]] consteval bool arePrioritiesUnique() noexcept
        {
            constexpr std::array priorities{Priorities...};
            for (std::size_t i = 0U; i < priorities.size(); ++i)
            {
                if (priorities[i] == actors::ActiveObjectPriority::reserved)
                {
                    return false;
                }
                for (std::size_t j = i + 1U; j < priorities.size(); ++j)
                {
                    if (priorities[i] == priorities[j])
                    {
                        return false;
                    }
                }
            }
            return true;
        }
    } // namespace detail

    // Everything a new platform has to provide to join the network.
    struct ConnectivityPorts final
    {
        connectivity::wifi::interface::WiFi &wifi;
        connectivity::provisioning::interface::ProvisioningTransport &provisioningTransport;
        security::entropy::interface::EntropySource &entropy;
        cloud::device_api::interface::HttpsClient &https;
        cloud::device_api::interface::PayloadCodec const &codec;
        device::identity::DeviceId deviceId;
        // Used when the user leaves the server field empty; may itself be empty.
        configuration::settings::ServerUrl defaultServerUrl;
        // Optional; without it the log_upload flag has no effect.
        observability::logs::interface::LogSource *logSource{nullptr};
    };

    class SystemOrchestrator final
    {
    public:
        // One per actor; called whenever its event loop has proved to be alive.
        struct ProgressCallbacks final
        {
            actors::ProgressSignal::Callback display;
            actors::ProgressSignal::Callback cloudSync;
            actors::ProgressSignal::Callback wifi;
            actors::ProgressSignal::Callback provisioning;
            actors::ProgressSignal::Callback system;
        };

        explicit SystemOrchestrator(
            configuration::settings::interface::ConfigurationStore &configurationStore,
            human_machine_interface::display::interface::Display &display,
            human_machine_interface::input::interface::InputDevice &input,
            device::restart::interface::SystemRestart &systemRestart,
            ConnectivityPorts const &connectivity,
            observability::logs::LogEmitter logEmitter = {});

        SystemOrchestrator(SystemOrchestrator const &) = delete;
        SystemOrchestrator &operator=(SystemOrchestrator const &) = delete;
        SystemOrchestrator(SystemOrchestrator &&) = delete;
        SystemOrchestrator &operator=(SystemOrchestrator &&) = delete;

        [[nodiscard]] std::expected<void, SystemOrchestratorErrorStatus> orchestrate();
        void startProgress(ProgressCallbacks const &callbacks) noexcept;

    private:
        template <
            detail::ActiveObjectType AO,
            actors::ActiveObjectPriority Priority,
            std::size_t QueueCapacity = 10U,
            std::uint_fast16_t StackSizeBytes = 4096U>
        struct ManagedActor final
        {
            static_assert(
                Priority != actors::ActiveObjectPriority::reserved,
                "Priority 0 is reserved by QP/C++");
            static_assert(QueueCapacity > 0U, "Active object event queue must be non-empty");
            static_assert(StackSizeBytes >= 1024U, "Active object task stack is too small");

            // One additional slot for the single outstanding progress timer.
            using EventQueue = std::array<QP::QEvt const *, QueueCapacity + actors::PROGRESS_MARGIN>;

            template <typename... Args>
            explicit ManagedActor(Args &&...args)
                : ao(std::forward<Args>(args)...),
                  eventQueue{}
            {
            }

            AO ao;
            EventQueue eventQueue;

            void start()
            {
                static constexpr void const *parameters = nullptr;
                ao.start(
                    std::to_underlying(Priority),
                    eventQueue.data(),
                    static_cast<std::uint_fast16_t>(eventQueue.size()),
                    nullptr,
                    StackSizeBytes,
                    parameters);
            }
        };

        static_assert(
            detail::arePrioritiesUnique<
                actors::ActiveObjectPriority::cloudSync,
                actors::ActiveObjectPriority::network,
                actors::ActiveObjectPriority::provisioning,
                actors::ActiveObjectPriority::system,
                actors::ActiveObjectPriority::display>(),
            "Active Object priorities must be unique and non-zero");

        human_machine_interface::display::interface::Display &display_;
        human_machine_interface::input::interface::InputDevice &input_;
        ManagedActor<
            actors::WiFiAO,
            actors::ActiveObjectPriority::network,
            8U,
            4096U>
            wifiAO_;
        ManagedActor<
            actors::ProvisioningAO,
            actors::ActiveObjectPriority::provisioning,
            10U,
            4096U>
            provisioningAO_;
        ManagedActor<
            actors::CloudSyncAO,
            actors::ActiveObjectPriority::cloudSync,
            8U,
            4096U>
            cloudSyncAO_;
        ManagedActor<
            actors::SystemAO,
            actors::ActiveObjectPriority::system,
            10U,
            4096U>
            systemAO_;
        ManagedActor<
            actors::DisplayAO,
            actors::ActiveObjectPriority::display,
            10U,
            4096U>
            displayAO_;
    };
} // namespace runtime::application
