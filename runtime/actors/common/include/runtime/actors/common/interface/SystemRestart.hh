#pragma once

namespace runtime::actors::common::interface
{
    class SystemRestart
    {
    public:
        virtual ~SystemRestart() = default;
        virtual void restart() noexcept = 0;
    };
} // namespace runtime::actors::common::interface
