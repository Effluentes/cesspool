#include <runtime/actors/wifi_ao/WiFiAO.hh>

#include <runtime/actors/messaging/EventBus.hh>
#include <runtime/actors/messaging/TimeTicks.hh>

#include <chrono>
#include <utility>

namespace runtime::actors
{
    namespace
    {
        using namespace std::chrono_literals;
        using connectivity::wifi::interface::WiFiDisconnectReason;

        constexpr QP::QTimeEvtCtr CONNECT_TIMEOUT_TICKS = toQpTicks(20s);
        constexpr QP::QTimeEvtCtr IMMEDIATE_TICKS = toQpTicks(1ms);
        constexpr auto INITIAL_BACKOFF = 1s;
        constexpr auto MAXIMUM_BACKOFF = 60s;
        // A single authentication failure can be spurious (weak signal during the handshake).
        constexpr std::uint8_t MAX_VERIFICATION_ATTEMPTS = 2U;
    } // namespace

    WiFiAO::WiFiAO(
        connectivity::wifi::interface::WiFi &wifi,
        security::entropy::interface::EntropySource &entropy,
        observability::logs::LogEmitter logEmitter) noexcept
        : QP::QActive(Q_STATE_CAST(&WiFiAO::initial)),
          wifi_(wifi),
          entropy_(entropy),
          logger_(observability::logs::scopes::WIFI_AO, logEmitter),
          connectTimer_(this, std::to_underlying(Signals::WIFI_CONNECT_TIMEOUT_SIG), 0U),
          backoffTimer_(this, std::to_underlying(Signals::WIFI_BACKOFF_TIMEOUT_SIG), 0U),
          backoffPolicy_(INITIAL_BACKOFF, MAXIMUM_BACKOFF)
    {
    }

    // Listener callbacks run on the driver task. A dropped event is recovered by connectTimer_.
    void WiFiAO::onIpAcquired() noexcept
    {
        (void)bus::tryPost<Signals::WIFI_IP_ACQUIRED_SIG>(*this, nullptr, PROGRESS_MARGIN);
    }

    void WiFiAO::onDisconnected(WiFiDisconnectReason reason) noexcept
    {
        (void)bus::tryPost<Signals::WIFI_LINK_LOST_SIG>(
            *this,
            nullptr,
            PROGRESS_MARGIN,
            [reason](WifiLinkLostEvt &evt) noexcept { evt.reason = reason; });
    }

    void WiFiAO::acceptRequest(WifiConnectEvt const &request) noexcept
    {
        credentials_ = request.credentials;
        mode_ = request.mode;
        token_ = request.token;
        verificationAttempts_ = 0U;
        backoffPolicy_.reset();
    }

    bool WiFiAO::isActiveRequest(WifiConnectEvt const &request) const noexcept
    {
        return request.mode == WifiConnectMode::persistent && mode_ == WifiConnectMode::persistent &&
               request.credentials.ssid == credentials_.ssid &&
               request.credentials.password == credentials_.password;
    }

    bool WiFiAO::beginConnection() noexcept
    {
        if (!radioStarted_)
        {
            radioStarted_ = wifi_.start().has_value();
            if (!radioStarted_)
            {
                logger_.error("Wi-Fi radio start failed");
                return false;
            }
        }
        return wifi_.connect(credentials_.ssid.view(), credentials_.password.view()).has_value();
    }

    void WiFiAO::publishVerificationResult(bool succeeded, WiFiDisconnectReason reason) noexcept
    {
        bus::publish<Signals::WIFI_VERIFICATION_RESULT_SIG>(
            this,
            [this, succeeded, reason](WifiVerificationEvt &evt) noexcept
            {
                evt.succeeded = succeeded;
                evt.reason = reason;
                evt.token = token_;
            });
    }

    QP::QState WiFiAO::handleAttemptFailure(WiFiDisconnectReason reason) noexcept
    {
        logger_.warn("Wi-Fi connection attempt failed (reason={})", std::to_underlying(reason));
        if (mode_ == WifiConnectMode::verification)
        {
            ++verificationAttempts_;
            if (verificationAttempts_ >= MAX_VERIFICATION_ATTEMPTS)
            {
                publishVerificationResult(false, reason);
                return tran(&WiFiAO::off);
            }
        }
        return tran(&WiFiAO::backoff);
    }

    Q_STATE_DEF(WiFiAO, initial)
    {
        (void)e;
        wifi_.setListener(*this);
        logger_.info("Initializing WiFiAO");
        return tran(&WiFiAO::operational);
    }

    Q_STATE_DEF(WiFiAO, operational)
    {
        switch (e->sig)
        {
        case Q_INIT_SIG:
        {
            return tran(&WiFiAO::off);
        }

        case Signals::ACTOR_PROGRESS_SIG:
        {
            progress_.dispatch(e);
            return Q_HANDLED();
        }

        case Signals::WIFI_CONNECT_REQ_SIG:
        {
            acceptRequest(*Q_EVT_CAST(WifiConnectEvt));
            return tran(&WiFiAO::connecting);
        }

        case Signals::WIFI_STOP_SIG:
        {
            return tran(&WiFiAO::off);
        }

        default:
        {
            return super(&QP::QHsm::top);
        }
        }
    }

    Q_STATE_DEF(WiFiAO, off)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            logger_.info("State: OFF");
            if (radioStarted_)
            {
                (void)wifi_.disconnect();
            }
            return Q_HANDLED();
        }

        case Signals::WIFI_STOP_SIG:
        {
            return Q_HANDLED();
        }

        default:
        {
            return super(&WiFiAO::operational);
        }
        }
    }

    Q_STATE_DEF(WiFiAO, stationMode)
    {
        switch (e->sig)
        {
        case Q_INIT_SIG:
        {
            return tran(&WiFiAO::connecting);
        }

        default:
        {
            return super(&WiFiAO::operational);
        }
        }
    }

    Q_STATE_DEF(WiFiAO, connecting)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            logger_.info("State: CONNECTING");
            // An entry action cannot transition, so a synchronous failure expires at once.
            connectTimer_.armX(beginConnection() ? CONNECT_TIMEOUT_TICKS : IMMEDIATE_TICKS, 0U);
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            connectTimer_.disarm();
            return Q_HANDLED();
        }

        case Signals::WIFI_IP_ACQUIRED_SIG:
        {
            if (mode_ == WifiConnectMode::verification)
            {
                // Proven credentials: keep the link alive from now on.
                mode_ = WifiConnectMode::persistent;
                publishVerificationResult(true, WiFiDisconnectReason::unspecified);
            }
            backoffPolicy_.reset();
            return tran(&WiFiAO::connected);
        }

        case Signals::WIFI_LINK_LOST_SIG:
        {
            return handleAttemptFailure(Q_EVT_CAST(WifiLinkLostEvt)->reason);
        }

        case Signals::WIFI_CONNECT_TIMEOUT_SIG:
        {
            return handleAttemptFailure(WiFiDisconnectReason::timeout);
        }

        default:
        {
            return super(&WiFiAO::stationMode);
        }
        }
    }

    Q_STATE_DEF(WiFiAO, backoff)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            backoffTimer_.armX(clampToQpTicks(backoffPolicy_.next(entropy_.next())), 0U);
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            backoffTimer_.disarm();
            return Q_HANDLED();
        }

        case Signals::WIFI_BACKOFF_TIMEOUT_SIG:
        {
            return tran(&WiFiAO::connecting);
        }

        default:
        {
            return super(&WiFiAO::stationMode);
        }
        }
    }

    Q_STATE_DEF(WiFiAO, connected)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            logger_.info("State: CONNECTED");
            bus::publish<Signals::NET_LINK_UP_SIG>(this);
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            bus::publish<Signals::NET_LINK_DOWN_SIG>(this);
            return Q_HANDLED();
        }

        case Signals::WIFI_CONNECT_REQ_SIG:
        {
            // Avoid dropping a healthy link, e.g. after SystemAO recovers from a fault.
            if (isActiveRequest(*Q_EVT_CAST(WifiConnectEvt)))
            {
                return Q_HANDLED();
            }
            return super(&WiFiAO::stationMode);
        }

        case Signals::WIFI_LINK_LOST_SIG:
        {
            logger_.warn("Wi-Fi link lost");
            return tran(&WiFiAO::backoff);
        }

        default:
        {
            return super(&WiFiAO::stationMode);
        }
        }
    }
} // namespace runtime::actors
