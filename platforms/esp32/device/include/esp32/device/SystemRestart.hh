#pragma once

#include <device/lifecycle/interface/SystemRestart.hh>

namespace esp32::device
{
    class SystemRestart final : public ::device::interface::SystemRestart
    {
    public:
        void restart() noexcept override;
    };
} // namespace esp32::device
