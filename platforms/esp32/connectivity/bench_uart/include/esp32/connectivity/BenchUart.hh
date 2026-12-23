#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

namespace esp32::connectivity
{
    // One owner per board, for the lifetime of the bench firmware. Never use from an ISR.
    class BenchUart final
    {
    public:
        static constexpr int TX_PIN = 32;
        static constexpr int RX_PIN = 33;
        static constexpr std::size_t MAX_LINE = 64U;

        BenchUart() noexcept = default;
        BenchUart(BenchUart const &) = delete;
        BenchUart &operator=(BenchUart const &) = delete;

        [[nodiscard]] bool init() noexcept;
        // A nonempty printable ASCII line without its terminator. Returns false if TX is busy.
        [[nodiscard]] bool send(std::string_view line) noexcept;
        // Strips LF or CRLF. The result borrows storage until the next receive().
        [[nodiscard]] std::optional<std::string_view> receive() noexcept;

    private:
        std::array<char, MAX_LINE> line_{};
        std::size_t size_{0U};
        bool initialized_{false};
        bool pendingCr_{false};
        bool discarding_{false};
    };
} // namespace esp32::connectivity
