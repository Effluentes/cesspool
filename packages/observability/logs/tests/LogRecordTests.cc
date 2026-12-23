#include <catch2/catch_test_macros.hpp>

#include <observability/logs/Format.hh>
#include <observability/logs/LogRecord.hh>
#include <observability/logs/Severity.hh>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

namespace
{
    using namespace observability::logs;

    template <typename... Args>
    LogRecord makeRecord(const char *format, Args... args)
    {
        LogRecord record{};
        record.format = format;
        record.argCount = static_cast<std::uint8_t>(sizeof...(Args));
        record.args = {makeArg(args)...};
        return record;
    }

    std::string render(LogRecord const &record)
    {
        std::array<char, 128U> buffer{};
        const auto size = renderMessage(record, buffer);
        REQUIRE(buffer[size] == '\0');
        return std::string{buffer.data(), size};
    }
} // namespace

TEST_CASE("Severity uses OpenTelemetry numbers and names", "[observability][severity][unit]")
{
    STATIC_REQUIRE(otelSeverityNumber(Severity::trace) == 1U);
    STATIC_REQUIRE(otelSeverityNumber(Severity::debug) == 5U);
    STATIC_REQUIRE(otelSeverityNumber(Severity::info) == 9U);
    STATIC_REQUIRE(otelSeverityNumber(Severity::warn) == 13U);
    STATIC_REQUIRE(otelSeverityNumber(Severity::error) == 17U);
    STATIC_REQUIRE(otelSeverityNumber(Severity::fatal) == 21U);

    REQUIRE(std::string_view{otelSeverityText(Severity::trace)} == "TRACE");
    REQUIRE(std::string_view{otelSeverityText(Severity::debug)} == "DEBUG");
    REQUIRE(std::string_view{otelSeverityText(Severity::info)} == "INFO");
    REQUIRE(std::string_view{otelSeverityText(Severity::warn)} == "WARN");
    REQUIRE(std::string_view{otelSeverityText(Severity::error)} == "ERROR");
    REQUIRE(std::string_view{otelSeverityText(Severity::fatal)} == "FATAL");
    REQUIRE(std::string_view{otelSeverityText(static_cast<Severity>(2U))} == "UNSPECIFIED");
}

TEST_CASE("Message token is the standard FNV-1a hash", "[observability][format][unit]")
{
    // Published reference values; a decoder on another platform must get the same ones.
    STATIC_REQUIRE(fnv1a("") == 0x811C9DC5U);
    STATIC_REQUIRE(fnv1a("a") == 0xE40C292CU);
    STATIC_REQUIRE(fnv1a("foobar") == 0xBF9CF968U);
}

TEST_CASE("Placeholders are counted without escaped braces", "[observability][format][unit]")
{
    STATIC_REQUIRE(countPlaceholders("") == 0U);
    STATIC_REQUIRE(countPlaceholders("plain text") == 0U);
    STATIC_REQUIRE(countPlaceholders("{}") == 1U);
    STATIC_REQUIRE(countPlaceholders("{}{} {}") == 3U);
    STATIC_REQUIRE(countPlaceholders("{{}}") == 0U);
    STATIC_REQUIRE(countPlaceholders("{{{}}}") == 1U);
    STATIC_REQUIRE(countPlaceholders("{x}") == 0U);
    STATIC_REQUIRE(countPlaceholders("open {") == 0U);
}

TEST_CASE("Only 32-bit numbers can be logged", "[observability][format][unit]")
{
    STATIC_REQUIRE(LogArgType<bool>);
    STATIC_REQUIRE(LogArgType<std::int8_t>);
    STATIC_REQUIRE(LogArgType<std::uint32_t>);
    STATIC_REQUIRE(LogArgType<float>);
    STATIC_REQUIRE_FALSE(LogArgType<double>);
    STATIC_REQUIRE_FALSE(LogArgType<std::uint64_t>);
    STATIC_REQUIRE_FALSE(LogArgType<const char *>);
}

TEST_CASE("Log arguments are rendered by type", "[observability][render][unit]")
{
    REQUIRE(render(makeRecord("{}", std::int8_t{-5})) == "-5");
    REQUIRE(render(makeRecord("{}", std::numeric_limits<std::int32_t>::min())) == "-2147483648");
    REQUIRE(render(makeRecord("{}", std::numeric_limits<std::uint32_t>::max())) == "4294967295");
    REQUIRE(render(makeRecord("{}", 1.5F)) == "1.50");
    REQUIRE(render(makeRecord("{}", true)) == "1");
    REQUIRE(render(makeRecord("a={} b={} c={} d={}", 1U, 2U, 3U, 4U)) == "a=1 b=2 c=3 d=4");
}

TEST_CASE("Message text is rendered literally around arguments", "[observability][render][unit]")
{
    REQUIRE(render(makeRecord("no arguments")) == "no arguments");
    REQUIRE(render(makeRecord("")).empty());
    REQUIRE(render(makeRecord("{{{}}}", 7U)) == "{7}");
    REQUIRE(render(makeRecord("100%s {}", 7U)) == "100%s 7");
    // A record from a damaged source must not read arguments that are not there.
    REQUIRE(render(makeRecord("{} {}", 7U)) == "7 {}");
    REQUIRE(render(makeRecord(nullptr)) == "<token>");
}

TEST_CASE("Rendered message never exceeds the buffer", "[observability][render][unit]")
{
    REQUIRE(renderMessage(makeRecord("text"), {}) == 0U);

    std::array<char, 1U> terminatorOnly{'x'};
    REQUIRE(renderMessage(makeRecord("text"), terminatorOnly) == 0U);
    REQUIRE(terminatorOnly[0U] == '\0');

    std::array<char, 4U> small{};
    REQUIRE(renderMessage(makeRecord("abcdef"), small) == 3U);
    REQUIRE(std::string_view{small.data()} == "abc");
    REQUIRE(renderMessage(makeRecord("{}", 123456U), small) == 3U);
    REQUIRE(std::string_view{small.data()} == "123");
    REQUIRE(renderMessage(makeRecord("ab{}", 123456U), small) == 3U);
    REQUIRE(std::string_view{small.data()} == "ab1");
}
