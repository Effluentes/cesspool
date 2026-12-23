#pragma once

#include <monitoring/level/interface/TelemetryPort.hh>
#include <runtime/actors/messaging/EventBus.hh>

#include <chrono>
#include <optional>

namespace runtime::actors
{
    class TelemetryAO final : public QP::QActive
    {
    public:
        explicit TelemetryAO(monitoring::level::interface::TelemetryPort &port) noexcept;
        TelemetryAO(TelemetryAO const &) = delete;
        TelemetryAO &operator=(TelemetryAO const &) = delete;

        // Callable from any task; false when the queue is full.
        [[nodiscard]] bool submit(monitoring::level::Reading reading) noexcept;

        using History = monitoring::level::Recorder<16U>;
        // Only inspect on the actor thread or when dispatch is stopped.
        [[nodiscard]] auto const &incident() const noexcept { return incident_; }

    private:
        Q_STATE_DECL(initial);
        Q_STATE_DECL(active);
        void record(monitoring::level::Input input, std::chrono::microseconds received = {}) noexcept;

        monitoring::level::interface::TelemetryPort &port_;
        QP::QTimeEvt poll_;
        History history_{};
        std::optional<History> incident_{};
    };
} // namespace runtime::actors
