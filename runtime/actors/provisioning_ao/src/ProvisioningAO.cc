#include <runtime/actors/provisioning_ao/ProvisioningAO.hh>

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
        using connectivity::provisioning::ProvisioningError;

        constexpr QP::QTimeEvtCtr WINDOW_STEP_TICKS = toQpTicks(1min);
        constexpr std::uint8_t WINDOW_MINUTES = 5U;
        // Must exceed two WiFiAO attempts (20 s each) plus the backoff between them.
        constexpr QP::QTimeEvtCtr VERIFY_TIMEOUT_TICKS = toQpTicks(45s);
        constexpr QP::QTimeEvtCtr SAVE_TIMEOUT_TICKS = toQpTicks(5s);
        // Lets the phone receive the final status before Bluetooth is switched off.
        constexpr QP::QTimeEvtCtr LINGER_TICKS = toQpTicks(2s);
        constexpr QP::QTimeEvtCtr TRANSPORT_RESTART_TICKS = toQpTicks(10s);
        // Slots kept free for internal events when a peer floods the device with writes.
        constexpr std::uint_fast16_t PEER_EVENT_MARGIN = 4U + PROGRESS_MARGIN;

        [[nodiscard]] constexpr ProvisioningError toProvisioningError(WiFiDisconnectReason reason) noexcept
        {
            switch (reason)
            {
            case WiFiDisconnectReason::authenticationFailed:
                return ProvisioningError::authenticationFailed;
            case WiFiDisconnectReason::accessPointNotFound:
                return ProvisioningError::accessPointNotFound;
            case WiFiDisconnectReason::connectionLost:
            case WiFiDisconnectReason::timeout:
            case WiFiDisconnectReason::unspecified:
            default:
                return ProvisioningError::connectionFailed;
            }
        }
    } // namespace

    ProvisioningAO::ProvisioningAO(
        QP::QActive &networkAO,
        connectivity::provisioning::interface::ProvisioningTransport &transport,
        security::entropy::interface::EntropySource &entropy,
        observability::logs::LogEmitter logEmitter) noexcept
        : QP::QActive(Q_STATE_CAST(&ProvisioningAO::initial)),
          networkAO_(networkAO),
          transport_(transport),
          entropy_(entropy),
          logger_(observability::logs::scopes::PROVISIONING_AO, logEmitter),
          windowTimer_(this, std::to_underlying(Signals::PROVISIONING_WINDOW_TIMEOUT_SIG), 0U),
          stepTimer_(this, std::to_underlying(Signals::PROVISIONING_STEP_TIMEOUT_SIG), 0U),
          lingerTimer_(this, std::to_underlying(Signals::PROVISIONING_LINGER_TIMEOUT_SIG), 0U),
          restartTimer_(this, std::to_underlying(Signals::PROVISIONING_RESTART_TIMEOUT_SIG), 0U)
    {
    }

    // Listener callbacks run on the Bluetooth host task and only enqueue events.
    void ProvisioningAO::onPeerConnected() noexcept
    {
        (void)bus::tryPost<Signals::PROVISIONING_PEER_CONNECTED_SIG>(*this, nullptr, PEER_EVENT_MARGIN);
    }

    void ProvisioningAO::onPeerDisconnected() noexcept
    {
        (void)bus::tryPost<Signals::PROVISIONING_PEER_DISCONNECTED_SIG>(*this, nullptr, PEER_EVENT_MARGIN);
    }

    void ProvisioningAO::onPairingFailed() noexcept
    {
        (void)bus::tryPost<Signals::PROVISIONING_PAIRING_FAILED_SIG>(*this, nullptr, PEER_EVENT_MARGIN);
    }

    void ProvisioningAO::onCommand(std::span<std::byte const> frame) noexcept
    {
        const auto command = connectivity::provisioning::decodeCommand(frame);
        if (command.has_value())
        {
            (void)bus::tryPost<Signals::PROVISIONING_COMMAND_SIG>(
                *this,
                nullptr,
                PEER_EVENT_MARGIN,
                [&command](ProvisioningCommandEvt &evt) noexcept { evt.command = *command; });
            return;
        }
        (void)bus::tryPost<Signals::PROVISIONING_COMMAND_REJECTED_SIG>(
            *this,
            nullptr,
            PEER_EVENT_MARGIN,
            [&command](ProvisioningRejectedEvt &evt) noexcept { evt.error = command.error(); });
    }

    void ProvisioningAO::onTransportFailed() noexcept
    {
        (void)bus::tryPost<Signals::PROVISIONING_TRANSPORT_FAILED_SIG>(*this, nullptr, PROGRESS_MARGIN);
    }

    void ProvisioningAO::openWindow() noexcept
    {
        windowMinutesLeft_ = WINDOW_MINUTES;
        windowTimer_.rearm(WINDOW_STEP_TICKS);
    }

    // Replies to peer-triggered events stay on the transport: a peer must not be able to
    // flood the queue of the lower-priority DisplayAO.
    void ProvisioningAO::notifyPeer(Phase phase, Error error) noexcept
    {
        transport_.publishStatus({
            .phase = phase,
            .error = error,
            .requestId = requestId_,
            .attempt = attempt_});
    }

    void ProvisioningAO::publishStatus(Phase phase, Error error) noexcept
    {
        notifyPeer(phase, error);
        bus::publish<Signals::DISPLAY_PROVISIONING_STATUS_SIG>(
            this,
            [this, phase, error](ProvisioningViewEvt &evt) noexcept
            {
                evt.phase = phase;
                evt.error = error;
                evt.passkey = passkey_.text();
            });
    }

    void ProvisioningAO::requestVerification() noexcept
    {
        bus::post<Signals::WIFI_CONNECT_REQ_SIG>(
            networkAO_,
            this,
            [this](WifiConnectEvt &evt) noexcept
            {
                evt.credentials = candidate_.credentials;
                evt.mode = WifiConnectMode::verification;
                evt.token = attempt_;
            });
    }

    void ProvisioningAO::requestCommit() noexcept
    {
        bus::publish<Signals::WIFI_CREDENTIALS_VERIFIED_SIG>(
            this,
            [this](ProvisionedNetworkEvt &evt) noexcept
            {
                evt.credentials = candidate_.credentials;
                evt.serverUrl = candidate_.serverUrl;
            });
    }

    QP::QState ProvisioningAO::rejectAttempt(Error error) noexcept
    {
        logger_.warn("Provisioning attempt {} rejected (error={})", attempt_, std::to_underlying(error));
        lastError_ = error;
        candidate_ = {};
        if (!transportStarted_)
        {
            return tran(&ProvisioningAO::unavailable);
        }
        return peerConnected_ ? tran(&ProvisioningAO::awaitingCredentials)
                              : tran(&ProvisioningAO::advertising);
    }

    Q_STATE_DEF(ProvisioningAO, initial)
    {
        (void)e;
        transport_.setListener(*this);
        bus::subscribe<Signals::WIFI_VERIFICATION_RESULT_SIG>(*this);
        logger_.info("Initializing ProvisioningAO");
        return tran(&ProvisioningAO::idle);
    }

    Q_STATE_DEF(ProvisioningAO, supervised)
    {
        if (e->sig == Signals::ACTOR_PROGRESS_SIG)
        {
            progress_.dispatch(e);
            return Q_HANDLED();
        }
        return super(&QP::QHsm::top);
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
        {
            sessionKind_ = SessionKind::firstConfiguration;
            return tran(&ProvisioningAO::active);
        }

        case Signals::PROVISIONING_RECONFIGURE_SIG:
        {
            sessionKind_ = SessionKind::reconfiguration;
            return tran(&ProvisioningAO::active);
        }

        default:
        {
            return super(&ProvisioningAO::supervised);
        }
        }
    }

    Q_STATE_DEF(ProvisioningAO, active)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            passkey_ = connectivity::provisioning::PairingPasskey::generate(entropy_);
            lastError_ = Error::none;
            peerConnected_ = false;
            transportStarted_ = transport_.start(passkey_).has_value();
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            transport_.stop();
            candidate_ = {};
            return Q_HANDLED();
        }

        case Q_INIT_SIG:
        {
            return transportStarted_ ? tran(&ProvisioningAO::advertising)
                                     : tran(&ProvisioningAO::unavailable);
        }

        case Signals::CONFIGURATION_MISSING_SIG:
        {
            // SystemAO restarted first configuration, e.g. after fault recovery.
            sessionKind_ = SessionKind::firstConfiguration;
            return tran(&ProvisioningAO::active);
        }

        case Signals::PROVISIONING_TRANSPORT_FAILED_SIG:
        {
            return tran(&ProvisioningAO::unavailable);
        }

        case Signals::PROVISIONING_RESTART_TIMEOUT_SIG:
        {
            // Must be handled here: a transition from unavailable to its own superstate would
            // not run the entry action, which generates a passkey and starts the transport.
            if (transportStarted_)
            {
                return Q_HANDLED(); // Late timeout; a newer session is already running.
            }
            return tran(&ProvisioningAO::active);
        }

        case Signals::PROVISIONING_PAIRING_FAILED_SIG:
        {
            // A passkey is single-use: every failed attempt leaks information about it.
            logger_.warn("Pairing failed; rotating passkey");
            return tran(&ProvisioningAO::active);
        }

        case Signals::PROVISIONING_PEER_DISCONNECTED_SIG:
        {
            peerConnected_ = false;
            return tran(&ProvisioningAO::advertising);
        }

        case Signals::PROVISIONING_WINDOW_TIMEOUT_SIG:
        {
            --windowMinutesLeft_;
            if (windowMinutesLeft_ > 0U)
            {
                // rearm(), not armX(): a late timeout may find the timer already running.
                windowTimer_.rearm(WINDOW_STEP_TICKS);
                return Q_HANDLED();
            }
            if (sessionKind_ == SessionKind::reconfiguration)
            {
                logger_.info("Reconfiguration window expired");
                bus::publish<Signals::PROVISIONING_CANCELLED_SIG>(this);
                return tran(&ProvisioningAO::idle);
            }
            return tran(&ProvisioningAO::active);
        }

        default:
        {
            return super(&ProvisioningAO::supervised);
        }
        }
    }

    Q_STATE_DEF(ProvisioningAO, unavailable)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            logger_.error("Provisioning transport unavailable; retrying");
            peerConnected_ = false;
            transportStarted_ = false;
            publishStatus(Phase::unavailable, Error::none);
            transport_.stop();
            restartTimer_.armX(TRANSPORT_RESTART_TICKS, 0U);
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            restartTimer_.disarm();
            return Q_HANDLED();
        }

        // PROVISIONING_RESTART_TIMEOUT_SIG is left to active, which can re-enter itself.
        case Signals::PROVISIONING_PEER_DISCONNECTED_SIG:
        case Signals::PROVISIONING_PAIRING_FAILED_SIG:
        case Signals::PROVISIONING_TRANSPORT_FAILED_SIG:
        case Signals::PROVISIONING_WINDOW_TIMEOUT_SIG:
        {
            return Q_HANDLED();
        }

        default:
        {
            return super(&ProvisioningAO::active);
        }
        }
    }

    Q_STATE_DEF(ProvisioningAO, advertising)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            logger_.info("State: ADVERTISING");
            publishStatus(Phase::advertising, lastError_);
            openWindow();
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            windowTimer_.disarm();
            return Q_HANDLED();
        }

        case Signals::PROVISIONING_PEER_CONNECTED_SIG:
        {
            peerConnected_ = true;
            return tran(&ProvisioningAO::awaitingCredentials);
        }

        case Signals::PROVISIONING_PEER_DISCONNECTED_SIG:
        {
            return Q_HANDLED();
        }

        default:
        {
            return super(&ProvisioningAO::active);
        }
        }
    }

    Q_STATE_DEF(ProvisioningAO, awaitingCredentials)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            logger_.info("State: AWAITING_CREDENTIALS");
            publishStatus(Phase::awaitingCredentials, lastError_);
            openWindow();
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            windowTimer_.disarm();
            return Q_HANDLED();
        }

        case Signals::PROVISIONING_COMMAND_SIG:
        {
            candidate_ = Q_EVT_CAST(ProvisioningCommandEvt)->command;
            requestId_ = candidate_.requestId;
            ++attempt_;
            return tran(&ProvisioningAO::verifying);
        }

        case Signals::PROVISIONING_COMMAND_REJECTED_SIG:
        {
            lastError_ = Q_EVT_CAST(ProvisioningRejectedEvt)->error;
            logger_.warn("Provisioning command rejected (error={})", std::to_underlying(lastError_));
            notifyPeer(Phase::awaitingCredentials, lastError_);
            return Q_HANDLED();
        }

        default:
        {
            return super(&ProvisioningAO::active);
        }
        }
    }

    Q_STATE_DEF(ProvisioningAO, verifying)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            logger_.info("State: VERIFYING (attempt={})", attempt_);
            lastError_ = Error::none;
            publishStatus(Phase::connecting, Error::none);
            stepTimer_.armX(VERIFY_TIMEOUT_TICKS, 0U);
            requestVerification();
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            stepTimer_.disarm();
            return Q_HANDLED();
        }

        case Signals::WIFI_VERIFICATION_RESULT_SIG:
        {
            auto const &result = *Q_EVT_CAST(WifiVerificationEvt);
            if (result.token != attempt_)
            {
                return Q_HANDLED(); // Late result of an abandoned attempt.
            }
            return result.succeeded ? tran(&ProvisioningAO::saving)
                                    : rejectAttempt(toProvisioningError(result.reason));
        }

        case Signals::PROVISIONING_STEP_TIMEOUT_SIG:
        {
            bus::post<Signals::WIFI_STOP_SIG>(networkAO_, this);
            return rejectAttempt(Error::connectionFailed);
        }

        case Signals::PROVISIONING_PEER_CONNECTED_SIG:
        {
            peerConnected_ = true;
            notifyPeer(Phase::connecting, Error::none);
            return Q_HANDLED();
        }

        case Signals::PROVISIONING_PEER_DISCONNECTED_SIG:
        {
            // Shared-antenna radios may drop Bluetooth while Wi-Fi associates: keep going.
            peerConnected_ = false;
            return Q_HANDLED();
        }

        case Signals::PROVISIONING_TRANSPORT_FAILED_SIG:
        {
            // The attempt can finish without a phone; a rejected one restarts the transport.
            transportStarted_ = false;
            peerConnected_ = false;
            return Q_HANDLED();
        }

        case Signals::PROVISIONING_COMMAND_SIG:
        {
            notifyPeer(Phase::connecting, Error::busy);
            return Q_HANDLED();
        }

        case Signals::PROVISIONING_PAIRING_FAILED_SIG:
        case Signals::PROVISIONING_WINDOW_TIMEOUT_SIG:
        {
            return Q_HANDLED();
        }

        default:
        {
            return super(&ProvisioningAO::active);
        }
        }
    }

    Q_STATE_DEF(ProvisioningAO, saving)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            logger_.info("State: SAVING");
            publishStatus(Phase::saving, Error::none);
            stepTimer_.armX(SAVE_TIMEOUT_TICKS, 0U);
            requestCommit();
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            stepTimer_.disarm();
            return Q_HANDLED();
        }

        case Signals::WIFI_CREDENTIALS_STORED_SIG:
        {
            return tran(&ProvisioningAO::completing);
        }

        case Signals::WIFI_CREDENTIALS_STORE_FAILED_SIG:
        case Signals::PROVISIONING_STEP_TIMEOUT_SIG:
        {
            return rejectAttempt(Error::storageFailure);
        }

        case Signals::PROVISIONING_PEER_CONNECTED_SIG:
        {
            peerConnected_ = true;
            return Q_HANDLED();
        }

        case Signals::PROVISIONING_PEER_DISCONNECTED_SIG:
        {
            peerConnected_ = false;
            return Q_HANDLED();
        }

        case Signals::PROVISIONING_TRANSPORT_FAILED_SIG:
        {
            transportStarted_ = false;
            peerConnected_ = false;
            return Q_HANDLED();
        }

        case Signals::PROVISIONING_PAIRING_FAILED_SIG:
        case Signals::PROVISIONING_WINDOW_TIMEOUT_SIG:
        {
            return Q_HANDLED();
        }

        default:
        {
            return super(&ProvisioningAO::active);
        }
        }
    }

    Q_STATE_DEF(ProvisioningAO, completing)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            logger_.info("State: COMPLETING");
            publishStatus(Phase::completed, Error::none);
            lingerTimer_.armX(LINGER_TICKS, 0U);
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            lingerTimer_.disarm();
            return Q_HANDLED();
        }

        case Signals::PROVISIONING_LINGER_TIMEOUT_SIG:
        {
            bus::publish<Signals::PROVISIONING_DONE_SIG>(this);
            return tran(&ProvisioningAO::idle);
        }

        case Signals::PROVISIONING_PEER_CONNECTED_SIG:
        case Signals::PROVISIONING_PEER_DISCONNECTED_SIG:
        case Signals::PROVISIONING_TRANSPORT_FAILED_SIG:
        case Signals::PROVISIONING_PAIRING_FAILED_SIG:
        case Signals::PROVISIONING_WINDOW_TIMEOUT_SIG:
        {
            return Q_HANDLED();
        }

        default:
        {
            return super(&ProvisioningAO::active);
        }
        }
    }
} // namespace runtime::actors
