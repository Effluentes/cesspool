// QP/C++ port without threads or real time, for repeatable host tests. Like the ESP-IDF port,
// QActive::start() runs the initial transition at once and QF::run() returns to the caller.
// Unlike it, no task is created: the test itself advances time and dispatches events.
#include <pthread.h>
#include <qpcpp.hpp>

Q_DEFINE_THIS_MODULE("deterministic_port")

namespace QP
{
    // The headers of the POSIX port declare this mutex as the critical section.
    pthread_mutex_t QF_pThreadMutex_ = PTHREAD_MUTEX_INITIALIZER;

    void QF_enterCriticalSection_()
    {
        pthread_mutex_lock(&QF_pThreadMutex_);
    }

    void QF_leaveCriticalSection_()
    {
        pthread_mutex_unlock(&QF_pThreadMutex_);
    }

    void QF::init() {}

    int_t QF::run()
    {
        onStartup();
        return 0;
    }

    void QActive::start(
        std::uint_fast8_t const prio,
        QEvt const **const qSto,
        std::uint_fast16_t const qLen,
        void *const,
        std::uint_fast16_t const stkSize,
        void const *const par)
    {
        // The same requirements as on the device.
        Q_REQUIRE_ID(
            200, (0U < prio) && (prio <= QF_MAX_ACTIVE) && (qSto != nullptr) && (qLen > 0U) && (stkSize > 0U));

        pthread_cond_init(&m_osObject, nullptr); // Signalled on every post; nobody waits for it.
        m_eQueue.init(qSto, qLen);
        m_prio = static_cast<std::uint8_t>(prio);
        QF::add_(this);
        this->init(par, m_prio);
    }
} // namespace QP
