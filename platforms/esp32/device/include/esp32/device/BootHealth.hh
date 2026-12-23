#pragma once

#include <observability/logs/Logger.hh>

#include <atomic>
#include <cstdint>

namespace esp32::device
{
    // One instance with static lifetime. Actor callbacks only latch progress.
    class BootHealth final
    {
    public:
        explicit BootHealth(::observability::logs::Logger logger) noexcept : logger_(logger) {}

        void start() noexcept;
        void inputStarted() noexcept { inputReady_.store(true); }
        void homeRendered() noexcept { homeReady_.store(true); }
        void startupFailed() noexcept { fault_.store(true); }

#ifdef CESSPOOL_BENCH_OTA
        void homePressed() noexcept { homePresses_.fetch_add(1U); }
#endif

    private:
        static void workerEntry(void *context);
        void checkStartup() const noexcept;
        void rejectPending() const noexcept;
#ifdef CESSPOOL_BENCH_OTA
        void installBenchImage() const noexcept;
#endif

        ::observability::logs::Logger logger_;
        bool pending_{false};
        std::atomic<bool> inputReady_{false};
        std::atomic<bool> homeReady_{false};
        std::atomic<bool> fault_{false};
#ifdef CESSPOOL_BENCH_OTA
        std::atomic<std::uint32_t> homePresses_{0U};
#endif
    };
} // namespace esp32::device
