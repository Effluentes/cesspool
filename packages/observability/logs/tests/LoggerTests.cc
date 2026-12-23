#include <catch2/catch_test_macros.hpp>

#include <observability/logs/Logger.hh>
#include <observability/logs/Scopes.hh>

#include <array>
#include <cstddef>
#include <string_view>
#include <vector>

namespace
{
    using namespace observability::logs;

    struct RecordingSink
    {
        std::vector<LogRecord> records{};

        void write(LogRecord const &record) noexcept
        {
            records.push_back(record);
        }
    };

    constexpr ModuleScope SCOPE{"Test", 77U};
} // namespace

TEST_CASE("Logger describes the message in the record", "[observability][logger][unit]")
{
    RecordingSink sink{};
    const Logger logger{SCOPE, LogEmitter::bind(sink)};
    logger.info("Fault code={} delta={}", 4099U, -1);

    REQUIRE(sink.records.size() == 1U);
    auto const &record = sink.records.front();
    REQUIRE(std::string_view{record.format} == "Fault code={} delta={}");
    REQUIRE(std::string_view{record.scopeName} == "Test");
    REQUIRE(record.moduleId == 77U);
    REQUIRE(record.token == fnv1a("Fault code={} delta={}"));
    REQUIRE(record.severity == Severity::info);
    REQUIRE(record.argCount == 2U);
    REQUIRE(record.args[0U].type == LogArg::Type::u32);
    REQUIRE(record.args[0U].v.u == 4099U);
    REQUIRE(record.args[1U].type == LogArg::Type::i32);
    REQUIRE(record.args[1U].v.i == -1);
    REQUIRE(record.args[2U].type == LogArg::Type::none);
}

TEST_CASE("Every logger method has its own severity", "[observability][logger][unit]")
{
    RecordingSink sink{};
    const Logger logger{SCOPE, LogEmitter::bind(sink), Severity::trace};
    logger.trace("message");
    logger.debug("message");
    logger.info("message");
    logger.warn("message");
    logger.error("message");
    logger.fatal("message");

    constexpr std::array EXPECTED{
        Severity::trace, Severity::debug, Severity::info, Severity::warn, Severity::error, Severity::fatal};
    REQUIRE(sink.records.size() == EXPECTED.size());
    for (std::size_t index = 0U; index < EXPECTED.size(); ++index)
    {
        CAPTURE(index);
        REQUIRE(sink.records[index].severity == EXPECTED[index]);
    }
}

TEST_CASE("Logger drops messages below its severity", "[observability][logger][unit]")
{
    RecordingSink sink{};
    Logger logger{SCOPE, LogEmitter::bind(sink)};

    REQUIRE_FALSE(logger.enabled(Severity::debug));
    REQUIRE(logger.enabled(Severity::info));
    logger.debug("dropped");
    logger.info("kept");
    REQUIRE(sink.records.size() == 1U);

    logger.setMinSeverity(Severity::error);
    logger.warn("dropped");
    logger.error("kept");
    REQUIRE(sink.records.size() == 2U);
    REQUIRE(sink.records.back().severity == Severity::error);
}

TEST_CASE("Shared level changes every logger at once", "[observability][logger][unit]")
{
    RecordingSink sink{};
    LevelControl level{};
    const auto emitter = LogEmitter::bind(sink, level);
    const Logger first{SCOPE, emitter};
    const Logger second{SCOPE, emitter, Severity::error};

    first.debug("dropped");
    second.info("kept: the shared level takes precedence");
    REQUIRE(sink.records.size() == 1U);

    emitter.setMinSeverity(Severity::trace);
    REQUIRE(level.get() == Severity::trace);
    first.trace("kept");
    second.trace("kept");
    REQUIRE(sink.records.size() == 3U);

    // Without a shared level the call has no effect.
    LogEmitter::bind(sink).setMinSeverity(Severity::fatal);
    REQUIRE(level.get() == Severity::trace);
}

TEST_CASE("Trace context applies only to the derived logger", "[observability][logger][unit]")
{
    RecordingSink sink{};
    const Logger logger{SCOPE, LogEmitter::bind(sink)};

    TraceContext context{};
    context.traceId[0U] = 0xABU;
    context.spanId[7U] = 0xCDU;
    context.flags = 1U;
    logger.withTrace(context).info("correlated");
    logger.info("plain");

    REQUIRE(sink.records.size() == 2U);
    REQUIRE(sink.records[0U].trace.traceId == context.traceId);
    REQUIRE(sink.records[0U].trace.spanId == context.spanId);
    REQUIRE(sink.records[0U].trace.flags == 1U);
    REQUIRE(sink.records[1U].trace.traceId == TraceContext{}.traceId);
    REQUIRE(sink.records[1U].trace.flags == 0U);
}

TEST_CASE("Logger without a sink is silent", "[observability][logger][unit]")
{
    const Logger logger{SCOPE};
    logger.fatal("nobody listens");
    LogEmitter{}(LogRecord{});
    SUCCEED();
}

TEST_CASE("Every module scope has its own ID and name", "[observability][scopes][unit]")
{
    constexpr std::array ALL{
        scopes::BOOT,
        scopes::APP,
        scopes::SYSTEM_ORCHESTRATOR,
        scopes::SYSTEM_AO,
        scopes::DISPLAY_AO,
        scopes::PROVISIONING_AO,
        scopes::WIFI_AO,
        scopes::CONFIGURATION_STORE,
        scopes::CLOUD_SYNC_AO,
        scopes::BLE_PROVISIONING,
        scopes::WIFI_STATION,
        scopes::HTTPS_CLIENT,
        scopes::SIMULATED_PROVISIONING};

    for (std::size_t index = 0U; index < ALL.size(); ++index)
    {
        CAPTURE(ALL[index].name);
        REQUIRE(ALL[index].id != 0U);
        for (std::size_t other = index + 1U; other < ALL.size(); ++other)
        {
            REQUIRE(ALL[index].id != ALL[other].id);
            REQUIRE(std::string_view{ALL[index].name} != std::string_view{ALL[other].name});
        }
    }
}
