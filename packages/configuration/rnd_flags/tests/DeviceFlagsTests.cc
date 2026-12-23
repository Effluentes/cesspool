#include <catch2/catch_test_macros.hpp>

#include <configuration/rnd_flags/DeviceFlags.hh>

#include <cstddef>
#include <type_traits>
#include <utility>

namespace
{
    using namespace configuration::rnd_flags;
} // namespace

TEST_CASE("Flags from rnd_flags.yaml have typed values", "[rnd_flags][generated][unit]")
{
    STATIC_REQUIRE(std::is_same_v<FlagTraits<FlagId::logLevel>::Type, LogLevel>);
    STATIC_REQUIRE(std::is_same_v<FlagTraits<FlagId::logUpload>::Type, bool>);

    FlagOverrides request{};
    REQUIRE(request.add(
        {.id = std::to_underlying(FlagId::logLevel), .value = std::to_underlying(LogLevel::trace)}));
    REQUIRE(request.add({.id = std::to_underlying(FlagId::logUpload), .value = 1U}));

    DeviceFlags flags{};
    REQUIRE(flags.synchronize(request));
    REQUIRE(flagValue<FlagId::logLevel>(flags) == LogLevel::trace);
    REQUIRE(flagValue<FlagId::logUpload>(flags));
}

TEST_CASE("Flag numbers never change", "[rnd_flags][generated][unit]")
{
    // The server uses the same numbers. Extend this list; do not edit existing entries.
    STATIC_REQUIRE(std::to_underlying(FlagId::logLevel) == 1U);
    STATIC_REQUIRE(std::to_underlying(FlagId::logUpload) == 2U);
}

TEST_CASE("Every generated flag has a valid default and index", "[rnd_flags][generated][unit]")
{
    for (auto const &flag : FLAGS)
    {
        CAPTURE(flag.name);
        REQUIRE(flag.id != 0U);
        REQUIRE(flag.accepts(flag.defaultValue));
    }
    REQUIRE(FLAGS[FlagTraits<FlagId::logLevel>::INDEX].name == "log_level");
    REQUIRE(FLAGS[FlagTraits<FlagId::logUpload>::INDEX].name == "log_upload");
}
