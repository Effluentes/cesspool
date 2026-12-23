#include <catch2/catch_test_macros.hpp>

#include <observability/logs/LogUploadQueue.hh>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <utility>

namespace
{
    using namespace observability::logs;

    class FakeSource final : public interface::LogSource
    {
    public:
        void setCapturing(bool enabled) noexcept override
        {
            capturing = enabled;
            if (!enabled)
            {
                records.clear();
            }
        }

        [[nodiscard]] std::optional<LogRecord> next() noexcept override
        {
            if (records.empty())
            {
                return std::nullopt;
            }
            const auto record = records.front();
            records.pop_front();
            return record;
        }

        [[nodiscard]] std::uint32_t takeDropped() noexcept override
        {
            return std::exchange(dropped, 0U);
        }

        void add(const char *message)
        {
            LogRecord record{};
            record.timestampUs = 1U;
            record.severity = Severity::info;
            record.scopeName = "s";
            record.format = message;
            records.push_back(record);
        }

        std::deque<LogRecord> records{};
        std::uint32_t dropped{0U};
        bool capturing{false};
    };

    template <std::size_t Capacity>
    std::string textOf(LogUploadQueue<Capacity> const &queue)
    {
        const auto bytes = queue.batch();
        return {reinterpret_cast<const char *>(bytes.data()), bytes.size()};
    }
} // namespace

TEST_CASE("Nothing is sent until log upload is enabled", "[logs][upload][unit]")
{
    FakeSource source;
    LogUploadQueue<128U> queue{&source};
    source.add("early");
    REQUIRE_FALSE(queue.prepareBatch());

    queue.setEnabled(true);
    REQUIRE(source.capturing);
    REQUIRE(queue.prepareBatch());
    REQUIRE(textOf(queue) == "1 INFO s early\n");
}

TEST_CASE("A batch is repeated until its delivery is confirmed", "[logs][upload][unit]")
{
    FakeSource source;
    LogUploadQueue<128U> queue{&source};
    queue.setEnabled(true);
    source.add("first");
    REQUIRE(queue.prepareBatch());

    source.add("second");
    REQUIRE(queue.prepareBatch());
    REQUIRE(textOf(queue) == "1 INFO s first\n");

    queue.confirmDelivery();
    REQUIRE(queue.prepareBatch());
    REQUIRE(textOf(queue) == "1 INFO s second\n");

    queue.confirmDelivery();
    REQUIRE_FALSE(queue.prepareBatch());
}

TEST_CASE("An entry that does not fit is kept for the next batch", "[logs][upload][unit]")
{
    FakeSource source;
    LogUploadQueue<20U> queue{&source}; // One line of 15 characters.
    queue.setEnabled(true);
    source.add("first");
    source.add("other");

    REQUIRE(queue.prepareBatch());
    REQUIRE(textOf(queue) == "1 INFO s first\n");
    queue.confirmDelivery();
    REQUIRE(queue.prepareBatch());
    REQUIRE(textOf(queue) == "1 INFO s other\n");
}

TEST_CASE("Lost entries are reported before the next ones", "[logs][upload][unit]")
{
    FakeSource source;
    LogUploadQueue<128U> queue{&source};
    queue.setEnabled(true);
    source.dropped = 3U;
    source.add("after");
    REQUIRE(queue.prepareBatch());
    REQUIRE(textOf(queue) == "dropped 3\n1 INFO s after\n");
}

TEST_CASE("A paused upload keeps its batch", "[logs][upload][unit]")
{
    FakeSource source;
    LogUploadQueue<128U> queue{&source};
    queue.setEnabled(true);
    source.add("kept");
    REQUIRE(queue.prepareBatch());

    queue.pause();
    REQUIRE_FALSE(queue.prepareBatch());
    queue.resume();
    REQUIRE(queue.prepareBatch());
    REQUIRE(textOf(queue) == "1 INFO s kept\n");
}

TEST_CASE("A restart forgets everything collected for the previous server", "[logs][upload][unit]")
{
    FakeSource source;
    LogUploadQueue<20U> queue{&source};
    queue.setEnabled(true);
    source.add("batch");
    source.add("spare");
    source.add("queue");
    REQUIRE(queue.prepareBatch());

    queue.restart();
    REQUIRE(queue.enabled());
    REQUIRE(source.capturing);
    REQUIRE_FALSE(queue.prepareBatch());
}

TEST_CASE("Without a log source there is nothing to send", "[logs][upload][unit]")
{
    LogUploadQueue<128U> queue{nullptr};
    queue.setEnabled(true);
    REQUIRE_FALSE(queue.prepareBatch());
}
