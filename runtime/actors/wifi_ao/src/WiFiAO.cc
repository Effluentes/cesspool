#include "runtime/actors/wifi_ao/WiFiAO.hh"

#include <runtime/actors/common/EventBus.hh>
#include <runtime/actors/common/Signals.hh>

namespace runtime::actors
{
    WiFiAO::WiFiAO() noexcept
        : QP::QActive(Q_STATE_CAST(&WiFiAO::initial))
    {
    }

    Q_STATE_DEF(WiFiAO, initial)
    {
        (void)e;
        return tran(&WiFiAO::operational);
    }

    Q_STATE_DEF(WiFiAO, operational)
    {
        switch (e->sig)
        {
        case Q_INIT_SIG:
            return tran(&WiFiAO::off);

        case Signals::WIFI_STOP_SIG:
        case Signals::FATAL_HW_ERROR_SIG:
            return tran(&WiFiAO::off);

        default:
            return super(&QP::QHsm::top);
        }
    }

    Q_STATE_DEF(WiFiAO, off)
    {
        switch (e->sig)
        {
        case Signals::WIFI_STOP_SIG:
        case Signals::FATAL_HW_ERROR_SIG:
            return Q_HANDLED();

        case Signals::WIFI_INITIALIZE_SIG:
            return tran(&WiFiAO::initializing);

        default:
            return super(&WiFiAO::operational);
        }
    }

    Q_STATE_DEF(WiFiAO, initializing)
    {
        switch (e->sig)
        {
        case Signals::WIFI_INITIALIZED_SIG:
            return tran(&WiFiAO::stationMode);

        case Signals::WIFI_PROVISIONING_REQUIRED_SIG:
            return tran(&WiFiAO::provisioning);

        case Signals::WIFI_STEP_TIMEOUT_SIG:
            return tran(&WiFiAO::off);

        default:
            return super(&WiFiAO::operational);
        }
    }

    Q_STATE_DEF(WiFiAO, provisioning)
    {
        switch (e->sig)
        {
        case Signals::WIFI_CREDENTIALS_RECEIVED_SIG:
            return tran(&WiFiAO::stationMode);

        case Signals::WIFI_PROVISIONING_TIMEOUT_SIG:
            return tran(&WiFiAO::off);

        default:
            return super(&WiFiAO::operational);
        }
    }

    Q_STATE_DEF(WiFiAO, stationMode)
    {
        switch (e->sig)
        {
        case Q_INIT_SIG:
            return tran(&WiFiAO::disconnected);

        default:
            return super(&WiFiAO::operational);
        }
    }

    Q_STATE_DEF(WiFiAO, disconnected)
    {
        switch (e->sig)
        {
        case Signals::WIFI_RETRY_TIMEOUT_SIG:
            return tran(&WiFiAO::connecting);

        default:
            return super(&WiFiAO::stationMode);
        }
    }

    Q_STATE_DEF(WiFiAO, connecting)
    {
        switch (e->sig)
        {
        case Q_INIT_SIG:
            return tran(&WiFiAO::scanning);

        case Signals::WIFI_CONNECTION_FAILED_SIG:
        case Signals::WIFI_STEP_TIMEOUT_SIG:
            return tran(&WiFiAO::disconnected);

        default:
            return super(&WiFiAO::stationMode);
        }
    }

    Q_STATE_DEF(WiFiAO, scanning)
    {
        switch (e->sig)
        {
        case Signals::WIFI_SCAN_DONE_SIG:
        case Signals::WIFI_SCAN_SKIPPED_SIG:
            return tran(&WiFiAO::associating);

        default:
            return super(&WiFiAO::connecting);
        }
    }

    Q_STATE_DEF(WiFiAO, associating)
    {
        switch (e->sig)
        {
        case Signals::WIFI_ASSOCIATION_DONE_SIG:
            return tran(&WiFiAO::acquiringIp);

        default:
            return super(&WiFiAO::connecting);
        }
    }

    Q_STATE_DEF(WiFiAO, acquiringIp)
    {
        switch (e->sig)
        {
        case Signals::WIFI_IP_ACQUIRED_SIG:
            return tran(&WiFiAO::connected);

        default:
            return super(&WiFiAO::connecting);
        }
    }

    Q_STATE_DEF(WiFiAO, connected)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
            bus::publish<Signals::NET_LINK_UP_SIG>(this);
            return Q_HANDLED();

        case Q_EXIT_SIG:
            bus::publish<Signals::NET_LINK_DOWN_SIG>(this);
            return Q_HANDLED();

        case Q_INIT_SIG:
            return tran(&WiFiAO::healthy);

        case Signals::WIFI_LINK_LOST_SIG:
            return tran(&WiFiAO::disconnected);

        default:
            return super(&WiFiAO::stationMode);
        }
    }

    Q_STATE_DEF(WiFiAO, healthy)
    {
        switch (e->sig)
        {
        case Signals::WIFI_HEALTH_DEGRADED_SIG:
            return tran(&WiFiAO::degraded);

        default:
            return super(&WiFiAO::connected);
        }
    }

    Q_STATE_DEF(WiFiAO, degraded)
    {
        switch (e->sig)
        {
        case Signals::WIFI_HEALTH_RESTORED_SIG:
            return tran(&WiFiAO::healthy);

        case Signals::WIFI_RECOVERY_FAILED_SIG:
            return tran(&WiFiAO::disconnected);

        default:
            return super(&WiFiAO::connected);
        }
    }
}
