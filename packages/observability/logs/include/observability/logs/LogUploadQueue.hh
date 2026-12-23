#pragma once

#include <observability/logs/LogBatch.hh>
#include <observability/logs/LogRecord.hh>
#include <observability/logs/interface/LogSource.hh>

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace observability::logs
{
    // Decides what is sent to a log server and when; the owner does the sending. A batch is kept
    // until its delivery is confirmed, so a failed upload loses nothing that was already taken.
    template <std::size_t BatchCapacity>
    class LogUploadQueue final
    {
    public:
        static constexpr std::string_view CONTENT_TYPE = LogBatch<BatchCapacity>::CONTENT_TYPE;

        // Without a source there is never anything to send.
        explicit LogUploadQueue(interface::LogSource *source) noexcept : source_{source} {}

        void setEnabled(bool enabled) noexcept
        {
            enabled_ = enabled;
            if (source_ != nullptr)
            {
                source_->setCapturing(enabled);
            }
            if (!enabled)
            {
                discardBatch();
            }
        }

        [[nodiscard]] bool enabled() const noexcept
        {
            return enabled_;
        }

        // Forgets all collected entries, for example because they belong to another server.
        void restart() noexcept
        {
            const bool enabled = enabled_;
            setEnabled(false);
            setEnabled(enabled);
        }

        // Prepares the next batch; false when there is nothing to send.
        [[nodiscard]] bool prepareBatch() noexcept
        {
            if (!enabled_ || paused_ || source_ == nullptr)
            {
                return false;
            }
            if (!batch_.empty())
            {
                return true; // Not confirmed yet: send the same batch again.
            }

            if (const auto dropped = source_->takeDropped(); dropped > 0U)
            {
                (void)batch_.appendDropped(dropped);
            }
            if (!pending_.has_value())
            {
                pending_ = source_->next();
            }
            while (pending_.has_value() && batch_.append(*pending_))
            {
                pending_ = source_->next();
            }
            return !batch_.empty();
        }

        [[nodiscard]] std::span<std::byte const> batch() const noexcept
        {
            return batch_.bytes();
        }

        void confirmDelivery() noexcept
        {
            batch_.clear();
        }

        // After a failure, until the server is known to answer again.
        void pause() noexcept
        {
            paused_ = true;
        }

        void resume() noexcept
        {
            paused_ = false;
        }

    private:
        void discardBatch() noexcept
        {
            batch_.clear();
            pending_.reset();
        }

        interface::LogSource *source_;
        LogBatch<BatchCapacity> batch_{};
        std::optional<LogRecord> pending_{}; // Did not fit the last batch.
        bool enabled_{false};
        bool paused_{false};
    };
} // namespace observability::logs
