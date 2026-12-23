#pragma once

#include <observability/logs/Logger.hh>

#include <cstdint>

// Details of a failed assertion, kept in RTC memory across the restart that follows it.
namespace esp32::device
{
    // Logs the reset reason and a crash recorded before the restart. Call once at boot.
    void reportPreviousCrash(::observability::logs::Logger const &logger) noexcept;

    // For the assertion handler: does not allocate, lock or log. `module` may be null.
    void recordAssertion(char const *module, std::int32_t location) noexcept;
} // namespace esp32::device
