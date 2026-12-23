#pragma once

#include <connectivity/provisioning/PairingPasskey.hh>
#include <connectivity/provisioning/ProvisioningProtocol.hh>
#include <connectivity/provisioning/interface/ProvisioningTransport.hh>
#include <observability/logs/Logger.hh>
#include <observability/logs/Scopes.hh>
#include <runtime/actors/messaging/Events.hh>
#include <runtime/actors/messaging/ProgressSignal.hh>
#include <runtime/actors/messaging/Signals.hh>
#include <security/entropy/interface/EntropySource.hh>

#include <cstddef>
#include <cstdint>
#include <span>

#include <qpcpp.hpp>

namespace runtime::actors
{
    // Drives one provisioning session: pairing, credential verification and commit.
    // Never writes configuration itself; SystemAO stays the single writer (ADR-003).
    class ProvisioningAO final : public QP::QActive,
                                 public connectivity::provisioning::interface::ProvisioningTransportListener
    {
    public:
        ProvisioningAO(
            QP::QActive &networkAO,
            connectivity::provisioning::interface::ProvisioningTransport &transport,
            security::entropy::interface::EntropySource &entropy,
            observability::logs::LogEmitter logEmitter = {}) noexcept;

        ProvisioningAO(ProvisioningAO const &) = delete;
        ProvisioningAO &operator=(ProvisioningAO const &) = delete;
        ProvisioningAO(ProvisioningAO &&) = delete;
        ProvisioningAO &operator=(ProvisioningAO &&) = delete;

        void onPeerConnected() noexcept override;
        void onPeerDisconnected() noexcept override;
        void onPairingFailed() noexcept override;
        void onCommand(std::span<std::byte const> frame) noexcept override;
        void onTransportFailed() noexcept override;

        void startProgress(ProgressSignal::Callback callback) noexcept { progress_.start(callback); }

    private:
        using Phase = connectivity::provisioning::ProvisioningPhase;
        using Error = connectivity::provisioning::ProvisioningError;

        enum class SessionKind : std::uint8_t
        {
            firstConfiguration, // Never gives up: the device is unusable without it.
            reconfiguration     // Closes after the pairing window expires.
        };

        Q_STATE_DECL(initial);
        Q_STATE_DECL(supervised);
        Q_STATE_DECL(idle);
        Q_STATE_DECL(active);
        Q_STATE_DECL(unavailable);
        Q_STATE_DECL(advertising);
        Q_STATE_DECL(awaitingCredentials);
        Q_STATE_DECL(verifying);
        Q_STATE_DECL(saving);
        Q_STATE_DECL(completing);

        void openWindow() noexcept;
        void notifyPeer(Phase phase, Error error) noexcept;
        void publishStatus(Phase phase, Error error) noexcept;
        void requestVerification() noexcept;
        void requestCommit() noexcept;
        QP::QState rejectAttempt(Error error) noexcept;

        QP::QActive &networkAO_;
        connectivity::provisioning::interface::ProvisioningTransport &transport_;
        security::entropy::interface::EntropySource &entropy_;
        observability::logs::Logger logger_;
        QP::QTimeEvt windowTimer_;
        QP::QTimeEvt stepTimer_;
        QP::QTimeEvt lingerTimer_;
        QP::QTimeEvt restartTimer_;
        ProgressSignal progress_{*this};

        connectivity::provisioning::PairingPasskey passkey_{};
        connectivity::provisioning::ProvisionCommand candidate_{};
        SessionKind sessionKind_{SessionKind::firstConfiguration};
        Error lastError_{Error::none};
        std::uint8_t requestId_{0U};
        std::uint8_t attempt_{0U};
        std::uint8_t windowMinutesLeft_{0U};
        bool transportStarted_{false};
        bool peerConnected_{false};
    };
} // namespace runtime::actors
