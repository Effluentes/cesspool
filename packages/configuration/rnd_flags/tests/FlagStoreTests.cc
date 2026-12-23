#include <catch2/catch_test_macros.hpp>

#include <configuration/rnd_flags/FlagStore.hh>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <initializer_list>

namespace
{
    using namespace std::chrono_literals;
    using configuration::rnd_flags::FlagDefinition;
    using configuration::rnd_flags::FlagOverride;
    using configuration::rnd_flags::FlagOverrides;

    // Independent of rnd_flags.yaml, so editing that file cannot break these tests.
    constexpr std::array<std::uint8_t, 3U> LEVELS{1U, 5U, 9U};
    constexpr std::array<std::uint8_t, 2U> SWITCH{0U, 1U};
    constexpr std::array<FlagDefinition, 2U> DEFINITIONS{
        FlagDefinition{
            .id = 7U, .name = "level", .defaultValue = 9U, .allowedValues = LEVELS, .expiresAfter = 100s},
        FlagDefinition{
            .id = 8U, .name = "feature", .defaultValue = 0U, .allowedValues = SWITCH, .expiresAfter = 0s}};

    constexpr std::size_t LEVEL = 0U;
    constexpr std::size_t FEATURE = 1U;
    using Store = configuration::rnd_flags::FlagStore<DEFINITIONS>;

    FlagOverrides overrides(std::initializer_list<FlagOverride> items)
    {
        FlagOverrides result{};
        for (auto const &item : items)
        {
            REQUIRE(result.add(item));
        }
        return result;
    }
} // namespace

TEST_CASE("Flags start with their default values", "[rnd_flags][unit]")
{
    const Store store{};
    REQUIRE(store.value(LEVEL) == 9U);
    REQUIRE(store.value(FEATURE) == 0U);
    REQUIRE_FALSE(store.counting());
}

TEST_CASE("Override lasts as long as the server repeats it", "[rnd_flags][unit]")
{
    Store store{};
    REQUIRE(store.synchronize(overrides({{.id = 7U, .value = 1U}, {.id = 8U, .value = 1U}})));
    REQUIRE(store.value(LEVEL) == 1U);
    REQUIRE(store.value(FEATURE) == 1U);
    REQUIRE_FALSE(store.synchronize(overrides({{.id = 7U, .value = 1U}, {.id = 8U, .value = 1U}})));

    REQUIRE(store.synchronize(overrides({{.id = 8U, .value = 1U}})));
    REQUIRE(store.value(LEVEL) == 9U);
    REQUIRE(store.value(FEATURE) == 1U);
    REQUIRE(store.synchronize({}));
    REQUIRE(store.value(FEATURE) == 0U);
}

TEST_CASE("Unknown flags and values are ignored", "[rnd_flags][security][unit]")
{
    Store store{};
    REQUIRE_FALSE(store.synchronize(overrides({{.id = 99U, .value = 1U}, {.id = 7U, .value = 2U}})));
    REQUIRE(store.value(LEVEL) == 9U);

    // An invalid value also ends an earlier override instead of keeping it silently.
    REQUIRE(store.synchronize(overrides({{.id = 7U, .value = 1U}})));
    REQUIRE(store.synchronize(overrides({{.id = 7U, .value = 2U}})));
    REQUIRE(store.value(LEVEL) == 9U);
}

TEST_CASE("Override expires on the device", "[rnd_flags][expiry][unit]")
{
    Store store{};
    REQUIRE(store.synchronize(overrides({{.id = 7U, .value = 1U}})));
    REQUIRE(store.counting());
    REQUIRE_FALSE(store.elapse(99s));
    REQUIRE(store.value(LEVEL) == 1U);
    REQUIRE(store.elapse(1s));
    REQUIRE(store.value(LEVEL) == 9U);
    REQUIRE_FALSE(store.counting());
    REQUIRE_FALSE(store.elapse(1s));
}

TEST_CASE("Repeating an override never extends it", "[rnd_flags][expiry][security][unit]")
{
    Store store{};
    const auto request = overrides({{.id = 7U, .value = 1U}});
    REQUIRE(store.synchronize(request));
    REQUIRE_FALSE(store.elapse(60s));
    REQUIRE_FALSE(store.synchronize(request));
    REQUIRE(store.elapse(40s));

    // Still requested, but already expired.
    REQUIRE_FALSE(store.synchronize(request));
    REQUIRE(store.value(LEVEL) == 9U);

    SECTION("a different value starts again")
    {
        REQUIRE(store.synchronize(overrides({{.id = 7U, .value = 5U}})));
        REQUIRE(store.value(LEVEL) == 5U);
    }
    SECTION("so does the same value after a pause")
    {
        REQUIRE_FALSE(store.synchronize({}));
        REQUIRE(store.synchronize(request));
        REQUIRE(store.value(LEVEL) == 1U);
    }
}

TEST_CASE("The shorter time limit wins", "[rnd_flags][expiry][unit]")
{
    Store store{};
    SECTION("server limit below the device limit")
    {
        REQUIRE(store.synchronize(overrides({{.id = 7U, .value = 1U, .remainingSeconds = 10U}})));
        REQUIRE(store.elapse(10s));
    }
    SECTION("server limit above the device limit")
    {
        REQUIRE(store.synchronize(overrides({{.id = 7U, .value = 1U, .remainingSeconds = 5000U}})));
        REQUIRE(store.elapse(100s));
    }
    SECTION("server shortens a running override")
    {
        REQUIRE(store.synchronize(overrides({{.id = 7U, .value = 1U}})));
        REQUIRE_FALSE(store.synchronize(overrides({{.id = 7U, .value = 1U, .remainingSeconds = 5U}})));
        REQUIRE(store.elapse(5s));
    }
    SECTION("server limits a flag that never expires by itself")
    {
        REQUIRE(store.synchronize(overrides({{.id = 8U, .value = 1U}})));
        REQUIRE_FALSE(store.counting());
        REQUIRE_FALSE(store.synchronize(overrides({{.id = 8U, .value = 1U, .remainingSeconds = 5U}})));
        REQUIRE(store.elapse(5s));
        REQUIRE(store.value(FEATURE) == 0U);
    }
}

TEST_CASE("Override list has a fixed capacity", "[rnd_flags][unit]")
{
    FlagOverrides list{};
    for (std::size_t index = 0U; index < FlagOverrides::CAPACITY; ++index)
    {
        REQUIRE(list.add({.id = 1U}));
    }
    REQUIRE_FALSE(list.add({.id = 1U}));
    REQUIRE(list.items().size() == FlagOverrides::CAPACITY);
}
