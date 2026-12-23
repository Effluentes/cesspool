#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <type_traits>

namespace observability::logs
{
    inline constexpr std::size_t MAX_LOG_ARGS = 4U;

    [[nodiscard]] constexpr std::uint32_t fnv1a(std::string_view text) noexcept
    {
        std::uint32_t hash = 2166136261U;
        for (const char ch : text)
        {
            hash = (hash ^ static_cast<std::uint8_t>(ch)) * 16777619U;
        }
        return hash;
    }

    // std::format-style placeholders: "{}" = argument, "{{" = literal '{'.
    [[nodiscard]] constexpr std::size_t countPlaceholders(std::string_view text) noexcept
    {
        std::size_t count = 0U;
        for (std::size_t i = 0U; i < text.size(); ++i)
        {
            if (text[i] != '{' || i + 1U >= text.size())
            {
                continue;
            }
            if (text[i + 1U] == '{')
            {
                ++i; // escaped literal
            }
            else if (text[i + 1U] == '}')
            {
                ++count;
                ++i;
            }
        }
        return count;
    }

    // Argument types that fit in 32 bits (ESP32 / Cortex-M friendly, zero heap).
    template <typename T>
    concept LogArgType =
        (std::is_integral_v<T> || std::is_floating_point_v<T>) && sizeof(T) <= 4U;

    // Intentionally undefined: invoking in a consteval context causes a compile-time error.
    void formatPlaceholderCountMismatch();

    // Compile-time verified format string (similar to std::format_string):
    // placeholder count "{}" must match sizeof...(Args).
    template <typename... Args>
    struct Fmt
    {
        const char *cstr;
        std::string_view text;
        std::uint32_t token; // FNV-1a hash for compact OTLP/radio wire encoding

        template <std::size_t N>
        consteval Fmt(const char (&literal)[N]) // NOLINT(google-explicit-constructor)
            : cstr{literal},
              text{literal, N - 1U},
              token{fnv1a(text)}
        {
            if (countPlaceholders(text) != sizeof...(Args))
            {
                formatPlaceholderCountMismatch();
            }
        }
    };
} // namespace observability::logs
