#pragma once

#include <observability/logs/Format.hh>
#include <observability/logs/Severity.hh>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <span>
#include <type_traits>

#include <sys/types.h>

namespace observability::logs
{
    struct LogArg
    {
        enum class Type : std::uint8_t
        {
            none,
            i32,
            u32,
            f32
        };

        Type type{Type::none};
        union Value
        {
            std::int32_t i;
            std::uint32_t u;
            float f;
        } v{};
    };

    template <LogArgType T>
    [[nodiscard]] constexpr LogArg makeArg(T value) noexcept
    {
        LogArg arg{};
        if constexpr (std::is_floating_point_v<T>)
        {
            arg.type = LogArg::Type::f32;
            arg.v.f = static_cast<float>(value);
        }
        else if constexpr (std::is_signed_v<T>)
        {
            arg.type = LogArg::Type::i32;
            arg.v.i = static_cast<std::int32_t>(value);
        }
        else
        {
            arg.type = LogArg::Type::u32; // includes bool
            arg.v.u = static_cast<std::uint32_t>(value);
        }
        return arg;
    }

    // OpenTelemetry LogRecord trace correlation fields (W3C Trace Context).
    struct TraceContext
    {
        std::array<std::uint8_t, 16U> traceId{};
        std::array<std::uint8_t, 8U> spanId{};
        std::uint8_t flags{};
    };

    // Trivially copyable OpenTelemetry-aligned log record (zero heap).
    // - Wire / OTLP exporters transmit {timestampUs, token, severity, moduleId, args, trace}.
    // - Local console exporters render `format` + `args` under `scopeName`.
    struct LogRecord
    {
        std::uint64_t timestampUs{};
        const char *format{nullptr};
        const char *scopeName{nullptr};
        std::uint32_t token{};
        Severity severity{Severity::info};
        std::uint8_t moduleId{};
        std::uint8_t argCount{};
        std::uint8_t reserved{};
        std::array<LogArg, MAX_LOG_ARGS> args{};
        TraceContext trace{};
    };

    static_assert(std::is_trivially_copyable_v<LogRecord>);
    static_assert(sizeof(LogRecord) <= 96U, "LogRecord must stay compact (<= 96 bytes)");

    // Zero-heap renderer for local serial/console exporters (replaces "{}" with LogArg values).
    inline std::size_t renderMessage(LogRecord const &record, std::span<char> buffer) noexcept
    {
        if (buffer.empty())
        {
            return 0U;
        }

        const char *const fmt = record.format != nullptr ? record.format : "<token>";
        std::size_t outPos = 0U;
        const std::size_t maxWrite = buffer.size() - 1U;
        std::size_t argIndex = 0U;

        auto appendChar = [&](char ch) noexcept
        {
            if (outPos < maxWrite)
            {
                buffer[outPos++] = ch;
            }
        };

        auto appendArg = [&](LogArg const &arg) noexcept
        {
            if (outPos >= maxWrite)
            {
                return;
            }
            const std::size_t remaining = buffer.size() - outPos;
            int written = 0;
            switch (arg.type)
            {
            case LogArg::Type::i32:
                written = std::snprintf(buffer.data() + outPos, remaining, "%ld", static_cast<long>(arg.v.i));
                break;
            case LogArg::Type::u32:
                written = std::snprintf(
                    buffer.data() + outPos, remaining, "%lu", static_cast<unsigned long>(arg.v.u));
                break;
            case LogArg::Type::f32:
                written = std::snprintf(
                    buffer.data() + outPos, remaining, "%.2f", static_cast<double>(arg.v.f));
                break;
            case LogArg::Type::none:
            default:
                return;
            }
            if (written > 0)
            {
                const auto advance = static_cast<std::size_t>(written);
                outPos = (outPos + advance < maxWrite) ? (outPos + advance) : maxWrite;
            }
        };

        for (std::size_t i = 0U; fmt[i] != '\0' && outPos < maxWrite; ++i)
        {
            if (fmt[i] == '{' && fmt[i + 1U] == '{')
            {
                appendChar('{');
                ++i;
            }
            else if (fmt[i] == '}' && fmt[i + 1U] == '}')
            {
                appendChar('}');
                ++i;
            }
            else if (fmt[i] == '{' && fmt[i + 1U] == '}' && argIndex < record.argCount &&
                     argIndex < MAX_LOG_ARGS)
            {
                appendArg(record.args[argIndex++]);
                ++i;
            }
            else
            {
                appendChar(fmt[i]);
            }
        }

        buffer[outPos] = '\0';
        return outPos;
    }
} // namespace observability::logs
