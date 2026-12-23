#include <esp32/device/HardwareAddress.hh>

#include <esp_err.h>
#include <esp_mac.h>

namespace esp32::device
{
    std::array<std::uint8_t, 6U> readHardwareAddress() noexcept
    {
        std::array<std::uint8_t, 6U> address{};
        ESP_ERROR_CHECK(esp_efuse_mac_get_default(address.data()));
        return address;
    }
} // namespace esp32::device
