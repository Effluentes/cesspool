#pragma once

#include <observability/logs/Emitter.hh>

#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

// Compile-time severity floor (e.g., Release build: -DOBS_MIN_SEVERITY=9 for Info+).
#ifndef OBS_MIN_SEVERITY
#define OBS_MIN_SEVERITY 1
#endif

namespace observability::logs
{
    // OpenTelemetry InstrumentationScope equivalent (e.g., {"SystemAO", 1}).
    struct ModuleScope
    {
        const char *name; // static literal lifetime
        std::uint8_t id;
    };

    // Lightweight value-type logger injected via constructor (no globals, no singletons).
    class Logger final
    {
    public:
        constexpr Logger(
            ModuleScope scope,
            LogEmitter emitter = {},
            Severity runtimeMin = Severity::info) noexcept
            : scope_{scope},
              emitter_{emitter},
              min_{runtimeMin}
        {
        }

        // A level shared through the emitter takes precedence over the logger's own level.
        [[nodiscard]] bool enabled(Severity severity) const noexcept
        {
            return std::to_underlying(severity) >= std::to_underlying(emitter_.minSeverity().value_or(min_));
        }

        void setMinSeverity(Severity severity) noexcept
        {
            min_ = severity;
        }

        // Returns a copy correlated with an OpenTelemetry trace_id / span_id.
        [[nodiscard]] constexpr Logger withTrace(TraceContext const &ctx) const noexcept
        {
            Logger copy{*this};
            copy.trace_ = ctx;
            return copy;
        }

        template <Severity S, typename... Args>
            requires(LogArgType<Args> && ...)
        void log(std::type_identity_t<Fmt<Args...>> fmt, Args... args) const noexcept
        {
            static_assert(sizeof...(Args) <= MAX_LOG_ARGS, "Too many log arguments");
            if constexpr (std::to_underlying(S) >= OBS_MIN_SEVERITY)
            {
                if (!enabled(S))
                {
                    return;
                }
                LogRecord record{};
                record.format = fmt.cstr;
                record.scopeName = scope_.name;
                record.token = fmt.token;
                record.severity = S;
                record.moduleId = scope_.id;
                record.argCount = static_cast<std::uint8_t>(sizeof...(Args));
                record.trace = trace_;
                [[maybe_unused]] std::size_t idx = 0U;
                ((record.args[idx++] = makeArg(args)), ...);
                emitter_(record);
            }
        }

        template <typename... Args>
        void trace(std::type_identity_t<Fmt<Args...>> fmt, Args... args) const noexcept
        {
            log<Severity::trace, Args...>(fmt, args...);
        }

        template <typename... Args>
        void debug(std::type_identity_t<Fmt<Args...>> fmt, Args... args) const noexcept
        {
            log<Severity::debug, Args...>(fmt, args...);
        }

        template <typename... Args>
        void info(std::type_identity_t<Fmt<Args...>> fmt, Args... args) const noexcept
        {
            log<Severity::info, Args...>(fmt, args...);
        }

        template <typename... Args>
        void warn(std::type_identity_t<Fmt<Args...>> fmt, Args... args) const noexcept
        {
            log<Severity::warn, Args...>(fmt, args...);
        }

        template <typename... Args>
        void error(std::type_identity_t<Fmt<Args...>> fmt, Args... args) const noexcept
        {
            log<Severity::error, Args...>(fmt, args...);
        }

        template <typename... Args>
        void fatal(std::type_identity_t<Fmt<Args...>> fmt, Args... args) const noexcept
        {
            log<Severity::fatal, Args...>(fmt, args...);
        }

    private:
        ModuleScope scope_;
        LogEmitter emitter_;
        Severity min_;
        TraceContext trace_{};
    };
} // namespace observability::logs
