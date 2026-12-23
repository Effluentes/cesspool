#pragma once

#include <observability/logs/Concepts.hh>

#include <cstdint>

#include <freertos/FreeRTOS.h>

namespace esp32::observability
{
    // Protects a few instructions against both cores and interrupts.
    class CriticalSection final
    {
    public:
        [[nodiscard]] std::uint32_t enter() noexcept
        {
            portENTER_CRITICAL_SAFE(&lock_);
            return 0U;
        }

        void exit(std::uint32_t) noexcept
        {
            portEXIT_CRITICAL_SAFE(&lock_);
        }

    private:
        portMUX_TYPE lock_ = portMUX_INITIALIZER_UNLOCKED;
    };

    static_assert(::observability::logs::CriticalSection<CriticalSection>);
} // namespace esp32::observability
