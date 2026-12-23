#include <esp32/connectivity/BenchUart.hh>

#include <array>
#include <charconv>
#include <cstdint>
#include <optional>
#include <string_view>
#include <system_error>

#include <esp_random.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <sdkconfig.h>

#ifdef CONFIG_CESSPOOL_SLAVE_ULTRASONIC
#include <esp32/measurement/Ultrasonic.hh>
#include <foundation/core/AllDistinct.hh>
#endif

namespace
{
    using esp32::connectivity::BenchUart;

    [[nodiscard]] std::optional<std::uint64_t> parsePoll(std::string_view line) noexcept
    {
        constexpr std::string_view PREFIX = "P ";
        if (!line.starts_with(PREFIX))
        {
            return std::nullopt;
        }
        line.remove_prefix(PREFIX.size());
        if (line.empty() || (line.size() > 1U && line.front() == '0'))
        {
            return std::nullopt;
        }
        std::uint64_t milliseconds{};
        const auto *end = line.data() + line.size();
        const auto result = std::from_chars(line.data(), end, milliseconds);
        if (result.ec != std::errc{} || result.ptr != end)
        {
            return std::nullopt;
        }
        return milliseconds;
    }

    [[nodiscard]] bool reply(
        BenchUart &uart, std::uint64_t pollMs, std::uint32_t session, std::uint32_t sequence,
        std::uint32_t levelMm) noexcept
    {
        std::array<char, BenchUart::MAX_LINE> line{'S'};
        auto *cursor = line.data() + 1;
        auto *end = line.data() + line.size();
        for (const auto value : std::array<std::uint64_t, 4U>{pollMs, session, sequence, levelMm})
        {
            if (cursor == end)
            {
                return false;
            }
            *cursor++ = ' ';
            const auto result = std::to_chars(cursor, end, value);
            if (result.ec != std::errc{})
            {
                return false;
            }
            cursor = result.ptr;
        }
        return uart.send(std::string_view{line.data(), cursor});
    }
} // namespace

extern "C" void app_main()
{
    static BenchUart uart;
    if (!uart.init())
    {
        return;
    }
#ifdef CONFIG_CESSPOOL_SLAVE_ULTRASONIC
    using esp32::measurement::Ultrasonic;
    static_assert(foundation::allDistinct(
        std::array{BenchUart::TX_PIN, BenchUart::RX_PIN, Ultrasonic::TRIGGER_PIN, Ultrasonic::ECHO_PIN}));
    static Ultrasonic sensor;
    if (!sensor.init())
    {
        return;
    }
#else
    constexpr std::array<std::uint32_t, 3U> DEMO_MM{1850U, 1550U, 500U};
#endif

    // A boot discriminator, not an authentication credential.
    const auto bootRandom = esp_random();
    const std::uint32_t session = bootRandom == 0U ? 1U : bootRandom;
    std::uint32_t sequence = 1U;
    while (sequence != 0U) // Do not reuse a sequence within this boot.
    {
        vTaskDelay(1U);
        const auto line = uart.receive();
        if (!line)
        {
            continue;
        }
        const auto poll = parsePoll(*line);
        if (!poll)
        {
            continue;
        }
#ifdef CONFIG_CESSPOOL_SLAVE_ULTRASONIC
        const auto level = sensor.measure();
        if (!level)
        {
            continue;
        }
        const auto levelMm = *level;
#else
        const auto levelMm = DEMO_MM[(sequence - 1U) % DEMO_MM.size()];
#endif
        if (reply(uart, *poll, session, sequence, levelMm))
        {
            ++sequence;
        }
    }
}
