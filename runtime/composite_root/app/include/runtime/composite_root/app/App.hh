#pragma once

#include <array>
#include <qpcpp.hpp>
#include <observability/logs/Logger.hh>
#include <observability/logs/Scopes.hh>
#include <runtime/actors/system_ao/SystemAO.hh>
#include <runtime/composite_root/system_orchestrator/SystemOrchestrator.hh>

namespace runtime::composite_root
{
    class App final
    {
    public:
        explicit App(
            SystemOrchestrator &orchestrator,
            observability::logs::LogEmitter logEmitter = {}) noexcept;

        App(App const &) = delete;
        App &operator=(App const &) = delete;
        App(App &&) = delete;
        App &operator=(App &&) = delete;

        void run();

    private:
        static constexpr std::size_t SMALL_POOL_CAPACITY = 32U;
        static constexpr std::size_t MEDIUM_POOL_CAPACITY = 16U;

        SystemOrchestrator &orchestrator_;
        observability::logs::Logger logger_;
        std::array<QP::QSubscrList, runtime::actors::Signals::MAX_SIG> subscrSto_;
        alignas(void *) std::array<QP::QEvt, SMALL_POOL_CAPACITY> smallPoolSto_;
        alignas(void *) std::array<runtime::actors::LargestEvt, MEDIUM_POOL_CAPACITY> mediumPoolSto_;
    };
} // namespace runtime::composite_root
