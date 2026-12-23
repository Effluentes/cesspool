#include <catch2/catch_test_macros.hpp>

#include <foundation/core/AllDistinct.hh>

#include <array>

TEST_CASE("Repeated values are found at compile time", "[foundation][unit]")
{
    STATIC_REQUIRE(foundation::core::allDistinct(std::array{1, 2, 3}));
    STATIC_REQUIRE_FALSE(foundation::core::allDistinct(std::array{1, 2, 1}));
}
