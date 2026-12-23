#include <runtime/composite_root/app/App.hh>

#include <cstdint>
#include <utility>

#include <qpcpp.hpp>

namespace runtime::composite_root
{
    App::App(
        SystemOrchestrator &orchestrator,
        observability::logs::LogEmitter logEmitter) noexcept
        : orchestrator_(orchestrator),
          logger_(observability::logs::scopes::APP, logEmitter),
          subscrSto_{},
          smallPoolSto_{},
          mediumPoolSto_{}
    {
    }

    void App::run(StartSupervision startSupervision)
    {
        QP::QF::init();
        QP::QF::psInit(subscrSto_.data(), static_cast<::enum_t>(subscrSto_.size()));

        // QP/C++ requires event pools to be initialized in ascending order of block size.
        static_assert(sizeof(QP::QEvt) <= sizeof(runtime::actors::LargestEvt));
        QP::QF::poolInit(
            smallPoolSto_.data(),
            smallPoolSto_.size() * sizeof(QP::QEvt),
            sizeof(QP::QEvt));
        QP::QF::poolInit(
            mediumPoolSto_.data(),
            mediumPoolSto_.size() * sizeof(runtime::actors::LargestEvt),
            sizeof(runtime::actors::LargestEvt));

        const auto result = orchestrator_.orchestrate();
        if (!result)
        {
            logger_.error(
                "System orchestration failed (error={})",
                static_cast<std::uint32_t>(std::to_underlying(result.error())));
        }

        // An input failure is not fatal: all actors have already started.
        const bool actorsStarted = result || result.error() == SystemOrchestratorErrorStatus::inputStartFailed;
        if (actorsStarted && startSupervision != nullptr)
        {
            orchestrator_.startProgress(startSupervision());
        }
        QP::QF::run();
    }
} // namespace runtime::composite_root
