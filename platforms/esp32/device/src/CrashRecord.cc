#include <esp32/device/CrashRecord.hh>

#include <array>
#include <cstring>

#include <esp_attr.h>
#include <esp_system.h>

namespace esp32::device
{
    namespace
    {
        constexpr std::uint32_t MAGIC = 0x51504352U; // "QPCR"

        struct CrashRecord
        {
            std::uint32_t magic;
            std::uint32_t assertCount;
            std::int32_t lastLocation;
            std::array<char, 32U> lastModule;
        };

        // Not initialized at boot, so it holds random data after power-on.
        RTC_NOINIT_ATTR CrashRecord g_record;

        void reset() noexcept
        {
            g_record.magic = MAGIC;
            g_record.assertCount = 0U;
            g_record.lastLocation = 0;
            g_record.lastModule.fill('\0');
        }
    } // namespace

    void reportPreviousCrash(::observability::logs::Logger const &logger) noexcept
    {
        const auto resetReason = esp_reset_reason();
        logger.info("Boot reset reason={}", static_cast<std::int32_t>(resetReason));

        if (resetReason == ESP_RST_POWERON || g_record.magic != MAGIC)
        {
            reset();
            return;
        }
        if (g_record.assertCount > 0U)
        {
            logger.error(
                "Previous QP assert detected (count={}, loc={})", g_record.assertCount, g_record.lastLocation);
        }
    }

    void recordAssertion(char const *module, std::int32_t location) noexcept
    {
        if (g_record.magic != MAGIC)
        {
            reset();
        }
        ++g_record.assertCount;
        g_record.lastLocation = location;
        g_record.lastModule.fill('\0');
        if (module != nullptr)
        {
            std::strncpy(g_record.lastModule.data(), module, g_record.lastModule.size() - 1U);
        }
    }
} // namespace esp32::device
