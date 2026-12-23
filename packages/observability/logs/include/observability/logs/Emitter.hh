#pragma once

#include <observability/logs/Concepts.hh>
#include <observability/logs/LevelControl.hh>

#include <optional>

namespace observability::logs
{
    // Zero-heap, non-virtual type erasure: function pointer + opaque context.
    // Domain and runtime modules depend only on LogEmitter, never on concrete sinks.
    class LogEmitter final
    {
    public:
        using Fn = void (*)(void *, LogRecord const &) noexcept;

        constexpr LogEmitter() noexcept = default; // Default no-op emitter drops records.
        constexpr LogEmitter(Fn fn, void *ctx, LevelControl *level = nullptr) noexcept
            : fn_{fn},
              ctx_{ctx},
              level_{level}
        {
        }

        template <LogSink S>
        [[nodiscard]] static LogEmitter bind(S &sink) noexcept
        {
            return bind(sink, nullptr);
        }

        // Every logger created from this emitter follows the shared level.
        template <LogSink S>
        [[nodiscard]] static LogEmitter bind(S &sink, LevelControl &level) noexcept
        {
            return bind(sink, &level);
        }

        void operator()(LogRecord const &record) const noexcept
        {
            if (fn_ != nullptr)
            {
                fn_(ctx_, record);
            }
        }

        // Has no effect on an emitter without a shared level.
        void setMinSeverity(Severity severity) const noexcept
        {
            if (level_ != nullptr)
            {
                level_->set(severity);
            }
        }

        [[nodiscard]] std::optional<Severity> minSeverity() const noexcept
        {
            return level_ != nullptr ? std::optional{level_->get()} : std::nullopt;
        }

    private:
        template <LogSink S>
        [[nodiscard]] static LogEmitter bind(S &sink, LevelControl *level) noexcept
        {
            return LogEmitter{
                [](void *context, LogRecord const &record) noexcept
                {
                    static_cast<S *>(context)->write(record);
                },
                &sink,
                level};
        }

        Fn fn_{nullptr};
        void *ctx_{nullptr};
        LevelControl *level_{nullptr};
    };
} // namespace observability::logs
