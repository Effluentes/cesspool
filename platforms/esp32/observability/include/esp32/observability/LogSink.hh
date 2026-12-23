#pragma once

#include <esp32/observability/ConsoleSink.hh>
#include <esp32/observability/CriticalSection.hh>
#include <esp32/observability/MonotonicClock.hh>
#include <observability/logs/CaptureSink.hh>

#include <cstddef>

namespace esp32::observability
{
    // Console output plus a RAM buffer for log upload (about 3 KB).
    inline constexpr std::size_t LOG_BUFFER_RECORDS = 32U;
    using LogSink = ::observability::logs::
        CaptureSink<ConsoleSink, MonotonicClock, CriticalSection, LOG_BUFFER_RECORDS>;
} // namespace esp32::observability
