#include <catch2/catch_test_macros.hpp>

#include <human_machine_interface/input/QuadratureDecoder.hh>

#include <initializer_list>
#include <utility>

namespace
{
    using human_machine_interface::input::QuadratureDecoder;

    // Levels of the clock and data outputs.
    using Levels = std::pair<bool, bool>;
    constexpr Levels REST{true, true};
    constexpr Levels CLOCK_LOW{false, true};
    constexpr Levels BOTH_LOW{false, false};
    constexpr Levels DATA_LOW{true, false};

    // Sum of all reported steps; clockwise counts as +1.
    int turn(QuadratureDecoder &decoder, std::initializer_list<Levels> changes)
    {
        int steps = 0;
        for (const auto &[clock, data] : changes)
        {
            steps += std::to_underlying(decoder.update(clock, data));
        }
        return steps;
    }
} // namespace

TEST_CASE("Encoder reports one step per detent in both directions", "[input][encoder][unit]")
{
    QuadratureDecoder decoder{};
    for (int detent = 0; detent < 5; ++detent)
    {
        REQUIRE(turn(decoder, {CLOCK_LOW, BOTH_LOW, DATA_LOW, REST}) == 1);
    }
    for (int detent = 0; detent < 5; ++detent)
    {
        REQUIRE(turn(decoder, {DATA_LOW, BOTH_LOW, CLOCK_LOW, REST}) == -1);
    }
}

TEST_CASE("Encoder ignores contact bounce", "[input][encoder][unit]")
{
    QuadratureDecoder decoder{};
    REQUIRE(turn(
                decoder,
                {CLOCK_LOW, REST, CLOCK_LOW, REST, CLOCK_LOW, BOTH_LOW, CLOCK_LOW, BOTH_LOW, DATA_LOW, BOTH_LOW,
                 DATA_LOW, REST, DATA_LOW, REST}) == 1);
    // Touched, but not turned to the next detent.
    REQUIRE(turn(decoder, {CLOCK_LOW, REST, DATA_LOW, REST}) == 0);
    REQUIRE(turn(decoder, {CLOCK_LOW, BOTH_LOW, CLOCK_LOW, REST}) == 0);
}

TEST_CASE("Encoder tolerates a missed change", "[input][encoder][unit]")
{
    QuadratureDecoder decoder{};
    REQUIRE(turn(decoder, {CLOCK_LOW, DATA_LOW, REST}) == 1);
    REQUIRE(turn(decoder, {DATA_LOW, CLOCK_LOW, REST}) == -1);
    REQUIRE(turn(decoder, {BOTH_LOW, DATA_LOW, REST}) == 1);
    REQUIRE(turn(decoder, {CLOCK_LOW, BOTH_LOW, REST}) == 1);
    REQUIRE(turn(decoder, {BOTH_LOW, CLOCK_LOW, REST}) == -1);
    // Nothing is left over for the next detent.
    REQUIRE(turn(decoder, {CLOCK_LOW, BOTH_LOW, DATA_LOW, REST}) == 1);
}

TEST_CASE("Encoder without a change reports nothing", "[input][encoder][unit]")
{
    QuadratureDecoder decoder{};
    REQUIRE(turn(decoder, {REST, REST, BOTH_LOW, BOTH_LOW, REST}) == 0);
}
