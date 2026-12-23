#include <catch2/catch_test_macros.hpp>

#include <human_machine_interface/input/ButtonDebouncer.hh>

namespace
{
    using human_machine_interface::input::ButtonDebouncer;

    int presses(ButtonDebouncer &button, bool down, int samples)
    {
        int count = 0;
        for (int index = 0; index < samples; ++index)
        {
            count += button.sample(down) ? 1 : 0;
        }
        return count;
    }
} // namespace

TEST_CASE("Button reports one press no matter how long it is held", "[input][button][unit]")
{
    ButtonDebouncer button{};
    REQUIRE(presses(button, false, 10) == 0);
    REQUIRE(presses(button, true, 100) == 1);
    REQUIRE(presses(button, false, 10) == 0);
    REQUIRE(presses(button, true, 100) == 1);
}

TEST_CASE("Button press counts only when it is stable", "[input][button][unit]")
{
    ButtonDebouncer button{};
    REQUIRE(presses(button, true, ButtonDebouncer::STABLE_SAMPLES) == 0);
    REQUIRE(button.sample(true));

    // Bounce on release must not look like another press.
    REQUIRE(presses(button, false, 2) == 0);
    REQUIRE(presses(button, true, 10) == 0);
}

TEST_CASE("Button ignores short glitches", "[input][button][unit]")
{
    ButtonDebouncer button{};
    for (int glitch = 0; glitch < 10; ++glitch)
    {
        REQUIRE(presses(button, true, 2) == 0);
        REQUIRE(presses(button, false, 2) == 0);
    }
}
