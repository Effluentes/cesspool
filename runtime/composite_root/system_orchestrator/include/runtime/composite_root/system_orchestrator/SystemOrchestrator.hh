#pragma once

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <utility>
#include <configuration/configuration/interface/ConfigurationStore.hh>
#include <runtime/actors/common/Priority.hh>
#include <runtime/actors/display_ao/DisplayAO.hh>
#include <runtime/actors/provisioning_ao/ProvisioningAO.hh>
#include <runtime/actors/system_ao/SystemAO.hh>
#include "runtime/composite_root/system_orchestrator/SystemOrchestratorErrorStatus.hh"

namespace runtime::composite_root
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
                if (priorities[i] == actors::ActiveObjectPriority::RESERVE_PRIORITY)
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

    class SystemOrchestrator final
    {
    public:
        explicit SystemOrchestrator(
            configuration::interface::ConfigurationStore &configurationStore,
            human_machine_interface::interface::Display &display,
            actors::common::interface::SystemRestart &systemRestart,
            observability::logs::LogEmitter logEmitter = {});

        SystemOrchestrator(SystemOrchestrator const &) = delete;
        SystemOrchestrator &operator=(SystemOrchestrator const &) = delete;
        SystemOrchestrator(SystemOrchestrator &&) = delete;
        SystemOrchestrator &operator=(SystemOrchestrator &&) = delete;

        [[nodiscard]] std::expected<void, SystemOrchestratorErrorStatus> orchestrate();

    private:
        template <
            detail::ActiveObjectType AO,
            actors::ActiveObjectPriority Priority,
            std::size_t QueueCapacity = 10U,
            std::uint_fast16_t StackSizeBytes = 4096U>
        struct ManagedActor final
        {
            static_assert(
                Priority != actors::ActiveObjectPriority::RESERVE_PRIORITY,
                "Priority 0 is reserved by QP/C++");
            static_assert(QueueCapacity > 0U, "Active object event queue must be non-empty");
            static_assert(StackSizeBytes >= 1024U, "Active object task stack is too small");

            using EventQueue = std::array<QP::QEvt const *, QueueCapacity>;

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
                actors::ActiveObjectPriority::PROVISIONING_AO_PRIORITY,
                actors::ActiveObjectPriority::SYSTEM_AO_PRIORITY,
                actors::ActiveObjectPriority::DISPLAY_AO_PRIORITY>(),
            "Active Object priorities must be unique and non-zero");

        human_machine_interface::interface::Display &display_;
        ManagedActor<
            actors::ProvisioningAO,
            actors::ActiveObjectPriority::PROVISIONING_AO_PRIORITY,
            8U,
            2048U>
            provisioningAO_;
        ManagedActor<
            actors::SystemAO,
            actors::ActiveObjectPriority::SYSTEM_AO_PRIORITY,
            10U,
            4096U>
            systemAO_;
        ManagedActor<
            actors::DisplayAO,
            actors::ActiveObjectPriority::DISPLAY_AO_PRIORITY,
            10U,
            4096U>
            displayAO_;
    };
} // namespace runtime::composite_root
