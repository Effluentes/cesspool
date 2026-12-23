#include <catch2/catch_test_macros.hpp>

#include <device/identity/DeviceId.hh>

#include <array>
#include <cstdint>

TEST_CASE("Device ID contains the hardware address in lowercase hex", "[cloud][device_id][unit]")
{
    constexpr std::array<std::uint8_t, device::identity::HARDWARE_ADDRESS_SIZE> ADDRESS{
        0x00U, 0x0FU, 0xA5U, 0xFFU, 0x10U, 0x9CU};
    REQUIRE(device::identity::makeDeviceId(ADDRESS).view() == "cesspool-000fa5ff109c");
}
