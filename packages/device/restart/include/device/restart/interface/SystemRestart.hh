#pragma once

namespace device::restart::interface
{
    class SystemRestart
    {
    public:
        virtual ~SystemRestart() = default;

        // Does not return on real hardware.
        virtual void restart() noexcept = 0;
    };
} // namespace device::restart::interface
