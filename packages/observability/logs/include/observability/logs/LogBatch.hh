#pragma once

#include <observability/logs/LogRecord.hh>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <system_error>

namespace observability::logs
{
    // UTF-8 text for a log server, one entry per line:
    //   <microseconds since boot> <severity> <scope> <message>
    //   dropped <number of lost entries>
    // Only complete lines are stored.
    template <std::size_t Capacity>
    class LogBatch final
    {
    public:
        static constexpr std::string_view CONTENT_TYPE = "text/plain";
        static constexpr std::size_t MAX_MESSAGE_LENGTH = 160U;

        // Returns false, without changing the batch, when the line does not fit.
        [[nodiscard]] bool append(LogRecord const &record) noexcept
        {
            std::array<char, MAX_MESSAGE_LENGTH> message{};
            const auto length = renderMessage(record, message);

            Line line{*this};
            line.put(record.timestampUs);
            line.put(" ");
            line.put(otelSeverityText(record.severity));
            line.put(" ");
            line.put(record.scopeName != nullptr ? record.scopeName : "-");
            line.put(" ");
            line.put(std::string_view{message.data(), length});
            return line.finish();
        }

        [[nodiscard]] bool appendDropped(std::uint32_t count) noexcept
        {
            Line line{*this};
            line.put("dropped ");
            line.put(std::uint64_t{count});
            return line.finish();
        }

        void clear() noexcept
        {
            size_ = 0U;
        }

        [[nodiscard]] bool empty() const noexcept
        {
            return size_ == 0U;
        }

        [[nodiscard]] std::span<std::byte const> bytes() const noexcept
        {
            return std::as_bytes(std::span{text_}.first(size_));
        }

    private:
        class Line final
        {
        public:
            explicit Line(LogBatch &batch) noexcept : batch_{batch}, position_{batch.size_} {}

            void put(std::string_view text) noexcept
            {
                if (!fits_ || text.size() > Capacity - position_)
                {
                    fits_ = false;
                    return;
                }
                std::ranges::copy(text, batch_.text_.data() + position_);
                position_ += text.size();
            }

            void put(std::uint64_t value) noexcept
            {
                std::array<char, 20U> digits{};
                const auto result = std::to_chars(digits.data(), digits.data() + digits.size(), value);
                put(std::string_view{digits.data(), result.ptr});
            }

            [[nodiscard]] bool finish() noexcept
            {
                put("\n");
                if (fits_)
                {
                    batch_.size_ = position_;
                }
                return fits_;
            }

        private:
            LogBatch &batch_;
            std::size_t position_;
            bool fits_{true};
        };

        std::array<char, Capacity> text_{};
        std::size_t size_{0U};
    };
} // namespace observability::logs
