#include <esp32/device/SystemRestart.hh>

#include <esp_system.h>

namespace esp32::device
{
    void SystemRestart::restart() noexcept
    {
        esp_restart();
    }
} // namespace esp32::device
