#pragma once

#include <device/restart/interface/SystemRestart.hh>

namespace esp32::device
{
    class SystemRestart final : public ::device::restart::interface::SystemRestart
    {
    public:
        void restart() noexcept override;
    };
} // namespace esp32::device
