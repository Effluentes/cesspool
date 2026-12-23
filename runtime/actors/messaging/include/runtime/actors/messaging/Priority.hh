#pragma once

#include <cstdint>
#include <limits>

namespace runtime::actors
{
    using Priority = std::uint_fast8_t;
    enum class ActiveObjectPriority : Priority
    {
        reserved = 0,
        display,
        cloudSync,
        network,
        provisioning,
        system
    };
}
