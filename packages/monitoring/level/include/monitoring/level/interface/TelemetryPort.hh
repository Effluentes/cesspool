#pragma once

#include <monitoring/level/Recorder.hh>

#include <chrono>

namespace monitoring::level::interface
{
    // Called in the actor's run-to-completion step. A poll step requests one new measurement.
    class TelemetryPort
    {
    public:
        virtual ~TelemetryPort() = default;

        [[nodiscard]] virtual std::chrono::microseconds clockUs() const noexcept = 0;
        virtual void emit(Step const &step, std::chrono::microseconds latency) noexcept = 0;

        [[nodiscard]] Time now() const noexcept
        {
            return std::chrono::duration_cast<Time>(clockUs());
        }
    };
} // namespace monitoring::level::interface
