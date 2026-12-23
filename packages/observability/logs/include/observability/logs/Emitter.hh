#pragma once

#include "observability/logs/Concepts.hh"

namespace observability::logs
{
    // Zero-heap, non-virtual type erasure: function pointer + opaque context.
    // Domain and runtime modules depend only on LogEmitter, never on concrete sinks.
    class LogEmitter final
    {
    public:
        using Fn = void (*)(void *, LogRecord const &) noexcept;

        constexpr LogEmitter() noexcept = default; // Default no-op emitter drops records.
        constexpr LogEmitter(Fn fn, void *ctx) noexcept
            : fn_{fn},
              ctx_{ctx}
        {
        }

        template <LogSink S>
        [[nodiscard]] static LogEmitter bind(S &sink) noexcept
        {
            return LogEmitter{
                [](void *context, LogRecord const &record) noexcept
                {
                    static_cast<S *>(context)->write(record);
                },
                &sink};
        }

        void operator()(LogRecord const &record) const noexcept
        {
            if (fn_ != nullptr)
            {
                fn_(ctx_, record);
            }
        }

    private:
        Fn fn_{nullptr};
        void *ctx_{nullptr};
    };
} // namespace observability::logs
