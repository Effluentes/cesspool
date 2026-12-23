#pragma once

#include <monitoring/level/interface/TelemetryPort.hh>
#include <runtime/actors/common/Events.hh>
#include <runtime/actors/telemetry_ao/TelemetryAO.hh>

#include <array>
#include <cstddef>

#include <qpcpp.hpp>

namespace runtime::composite_root
{
    // The bench counterpart of App: TelemetryAO alone, without the production actors.
    // Only one instance per process, because QP/C++ keeps global state.
    class TelemetryApp final
    {
    public:
        explicit TelemetryApp(monitoring::level::interface::TelemetryPort &port) noexcept : actor_{port} {}

        TelemetryApp(TelemetryApp const &) = delete;
        TelemetryApp &operator=(TelemetryApp const &) = delete;

        void run();

        [[nodiscard]] actors::TelemetryAO &actor() noexcept
        {
            return actor_;
        }

    private:
        static constexpr std::size_t QUEUE_CAPACITY = 8U;
        static constexpr std::size_t SMALL_POOL_CAPACITY = 32U;
        static constexpr std::size_t MEDIUM_POOL_CAPACITY = 16U;

        actors::TelemetryAO actor_;
        std::array<QP::QEvt const *, QUEUE_CAPACITY> queue_{};
        alignas(void *) std::array<QP::QEvt, SMALL_POOL_CAPACITY> smallPoolSto_{};
        alignas(actors::LargestEvt) std::array<actors::LargestEvt, MEDIUM_POOL_CAPACITY> mediumPoolSto_{};
    };
} // namespace runtime::composite_root
