#pragma once

#include <array>
#include <cstdint>

namespace esp32::device
{
    // Factory-programmed MAC address, unique for each chip.
    [[nodiscard]] std::array<std::uint8_t, 6U> readHardwareAddress() noexcept;
} // namespace esp32::device
