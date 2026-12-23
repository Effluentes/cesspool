#include <catch2/catch_test_macros.hpp>

#include <foundation/core/Crc32.hh>

#include <array>
#include <cstddef>

TEST_CASE("CRC-32 matches the IEEE 802.3 reference values", "[foundation][crc][unit]")
{
    constexpr std::array<std::byte, 9U> DIGITS{
        std::byte{'1'}, std::byte{'2'}, std::byte{'3'}, std::byte{'4'}, std::byte{'5'},
        std::byte{'6'}, std::byte{'7'}, std::byte{'8'}, std::byte{'9'}};
    STATIC_REQUIRE(foundation::core::crc32(DIGITS) == 0xCBF43926U);
    STATIC_REQUIRE(foundation::core::crc32({}) == 0U);
}
