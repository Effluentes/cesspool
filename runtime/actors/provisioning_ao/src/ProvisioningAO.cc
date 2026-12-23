#include "runtime/actors/provisioning_ao/ProvisioningAO.hh"

#include <runtime/actors/common/Signals.hh>

namespace runtime::actors
{
    ProvisioningAO::ProvisioningAO(observability::logs::LogEmitter logEmitter) noexcept
        : QP::QActive(Q_STATE_CAST(&ProvisioningAO::initial)),
          logger_(observability::logs::scopes::PROVISIONING_AO, logEmitter)
    {
    }

    Q_STATE_DEF(ProvisioningAO, initial)
    {
        (void)e;
        logger_.info("Initializing ProvisioningAO");
        return tran(&ProvisioningAO::idle);
    }

    Q_STATE_DEF(ProvisioningAO, idle)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            logger_.info("State: IDLE");
            return Q_HANDLED();
        }
        case Signals::CONFIGURATION_MISSING_SIG:
        case Signals::PROVISIONING_RECONFIGURE_SIG:
        {
            logger_.info("Received provisioning request");
            return tran(&ProvisioningAO::provisioning);
        }
        default:
        {
            return super(&QP::QHsm::top);
        }
        }
    }

    Q_STATE_DEF(ProvisioningAO, provisioning)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            logger_.info("State: PROVISIONING");
            return Q_HANDLED();
        }
        case Q_EXIT_SIG:
        {
            logger_.debug("Exiting PROVISIONING state");
            return Q_HANDLED();
        }
        default:
        {
            return super(&QP::QHsm::top);
        }
        }
    }

} // namespace runtime::actors
