#include <esp32/connectivity/BenchUart.hh>

#include <esp32/board/Pins.hh>

#include <algorithm>

#include <driver/gpio.h>
#include <driver/uart.h>

namespace esp32::connectivity
{
    namespace
    {
        constexpr auto PORT = UART_NUM_2;
        constexpr int RX_BUFFER_BYTES = 512;
        static_assert(BenchUart::MAX_LINE + 1U <= UART_HW_FIFO_LEN(PORT));
        static_assert(
            GPIO_IS_VALID_OUTPUT_GPIO(board::BENCH_UART_TX_PIN),
            "rnd_flags.yaml: bench_uart.tx needs a pin that can be an output");

        [[nodiscard]] constexpr bool printable(char value) noexcept
        {
            return value >= ' ' && value <= '~';
        }
    } // namespace

    bool BenchUart::init() noexcept
    {
        if (initialized_)
        {
            return true;
        }

        uart_config_t config{};
        config.baud_rate = 115200;
        config.data_bits = UART_DATA_8_BITS;
        config.parity = UART_PARITY_DISABLE;
        config.stop_bits = UART_STOP_BITS_1;
        config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
        config.source_clk = UART_SCLK_DEFAULT;
        if (uart_driver_install(PORT, RX_BUFFER_BYTES, 0, 0, nullptr, 0) != ESP_OK)
        {
            return false;
        }
        if (uart_param_config(PORT, &config) != ESP_OK ||
            uart_set_pin(
                PORT,
                board::BENCH_UART_TX_PIN,
                board::BENCH_UART_RX_PIN,
                UART_PIN_NO_CHANGE,
                UART_PIN_NO_CHANGE) != ESP_OK)
        {
            (void)uart_driver_delete(PORT);
            return false;
        }
        initialized_ = true;
        return true;
    }

    bool BenchUart::send(std::string_view line) noexcept
    {
        // With a single writer and an idle FIFO, the entire frame fits without waiting for space.
        if (!initialized_ || line.empty() || line.size() > MAX_LINE ||
            !std::ranges::all_of(line, printable) || uart_wait_tx_done(PORT, 0U) != ESP_OK)
        {
            return false;
        }
        std::array<char, MAX_LINE + 1U> frame{};
        std::ranges::copy(line, frame.begin());
        frame[line.size()] = '\n';
        const auto length = line.size() + 1U;
        return uart_tx_chars(PORT, frame.data(), length) == static_cast<int>(length);
    }

    std::optional<std::string_view> BenchUart::receive() noexcept
    {
        if (!initialized_)
        {
            return std::nullopt;
        }

        // Limit work even if a peer sends a continuous stream without delimiters.
        for (std::size_t i = 0U; i < MAX_LINE + 2U; ++i)
        {
            char byte{};
            if (uart_read_bytes(PORT, &byte, 1U, 0U) != 1)
            {
                break;
            }
            if (byte == '\n')
            {
                const std::string_view line{line_.data(), size_};
                size_ = 0U;
                pendingCr_ = false;
                if (!discarding_ && !line.empty())
                {
                    return line;
                }
                discarding_ = false;
            }
            else if (discarding_ || pendingCr_)
            {
                discarding_ = true;
            }
            else if (byte == '\r')
            {
                pendingCr_ = true;
            }
            else if (size_ == MAX_LINE || !printable(byte))
            {
                discarding_ = true;
            }
            else
            {
                line_[size_++] = byte;
            }
        }
        return std::nullopt;
    }
} // namespace esp32::connectivity
