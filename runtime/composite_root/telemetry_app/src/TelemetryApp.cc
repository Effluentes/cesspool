#include <runtime/composite_root/telemetry_app/TelemetryApp.hh>

#include <cstdint>

namespace runtime::composite_root
{
    void TelemetryApp::run()
    {
        constexpr std::uint_fast8_t PRIORITY = 1U;
        constexpr std::uint_fast16_t STACK_SIZE_BYTES = 4096U;

        QP::QF::init();
        QP::QF::poolInit(smallPoolSto_.data(), sizeof(smallPoolSto_), sizeof(QP::QEvt));
        QP::QF::poolInit(mediumPoolSto_.data(), sizeof(mediumPoolSto_), sizeof(actors::LargestEvt));
        actor_.start(PRIORITY, queue_.data(), QUEUE_CAPACITY, nullptr, STACK_SIZE_BYTES, nullptr);
        (void)QP::QF::run();
    }
} // namespace runtime::composite_root
