#pragma once

#include <runtime/actors/messaging/Signals.hh>
#include <runtime/actors/messaging/TimeTicks.hh>

#include <chrono>
#include <cstdint>
#include <utility>

#include <qpcpp.hpp>

namespace runtime::actors
{
    // Reserve the timer's queue slot even when external callbacks arrive in bursts.
#ifdef CESSPOOL_ACTOR_WATCHDOG
    inline constexpr std::uint_fast16_t PROGRESS_MARGIN = 1U;
#else
    inline constexpr std::uint_fast16_t PROGRESS_MARGIN = 0U;
#endif

    // Private to the receiving actor. Only dispatching its own timer proves progress.
    class ProgressSignal final
    {
    public:
        using Callback = void (*)() noexcept;

        explicit ProgressSignal(QP::QActive &owner) noexcept
            : timer_(&owner, std::to_underlying(Signals::ACTOR_PROGRESS_SIG), 0U)
        {
        }

        // Called once at startup, before the first QP tick.
        void start(Callback callback) noexcept
        {
            callback_ = callback;
            timer_.armX(INTERVAL, 0U);
        }

        void dispatch(QP::QEvt const *event) noexcept
        {
            if (event == &timer_ && callback_ != nullptr)
            {
                callback_();
                // At most one probe can be queued, even during a prolonged stall.
                timer_.rearm(INTERVAL);
            }
        }

    private:
        static constexpr auto INTERVAL = toQpTicks(std::chrono::milliseconds{250});
        QP::QTimeEvt timer_;
        Callback callback_{nullptr};
    };
} // namespace runtime::actors
