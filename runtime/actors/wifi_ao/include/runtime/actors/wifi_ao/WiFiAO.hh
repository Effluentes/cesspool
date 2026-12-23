#pragma once

#include <connectivity/backoff/ExponentialBackoff.hh>
#include <connectivity/wifi/interface/WiFi.hh>
#include <observability/logs/Logger.hh>
#include <observability/logs/Scopes.hh>
#include <runtime/actors/common/Events.hh>
#include <runtime/actors/common/ProgressSignal.hh>
#include <runtime/actors/common/Signals.hh>
#include <security/entropy/interface/EntropySource.hh>

#include <cstdint>

#include <qpcpp.hpp>

namespace runtime::actors
{
    // Owns the station link. Accepts WIFI_CONNECT_REQ_SIG / WIFI_STOP_SIG and publishes
    // NET_LINK_UP_SIG, NET_LINK_DOWN_SIG and WIFI_VERIFICATION_RESULT_SIG.
    class WiFiAO final : public QP::QActive, public connectivity::interface::WiFiListener
    {
    public:
        WiFiAO(
            connectivity::interface::WiFi &wifi,
            security::interface::EntropySource &entropy,
            observability::logs::LogEmitter logEmitter = {}) noexcept;

        WiFiAO(WiFiAO const &) = delete;
        WiFiAO &operator=(WiFiAO const &) = delete;
        WiFiAO(WiFiAO &&) = delete;
        WiFiAO &operator=(WiFiAO &&) = delete;

        void onIpAcquired() noexcept override;
        void onDisconnected(connectivity::interface::WiFiDisconnectReason reason) noexcept override;

        void startProgress(ProgressSignal::Callback callback) noexcept { progress_.start(callback); }

    private:
        Q_STATE_DECL(initial);
        Q_STATE_DECL(operational);
        Q_STATE_DECL(off);
        Q_STATE_DECL(stationMode);
        Q_STATE_DECL(connecting);
        Q_STATE_DECL(backoff);
        Q_STATE_DECL(connected);

        void acceptRequest(WifiConnectEvt const &request) noexcept;
        [[nodiscard]] bool isActiveRequest(WifiConnectEvt const &request) const noexcept;
        [[nodiscard]] bool beginConnection() noexcept;
        QP::QState handleAttemptFailure(connectivity::interface::WiFiDisconnectReason reason) noexcept;
        void publishVerificationResult(
            bool succeeded, connectivity::interface::WiFiDisconnectReason reason) noexcept;

        connectivity::interface::WiFi &wifi_;
        security::interface::EntropySource &entropy_;
        observability::logs::Logger logger_;
        QP::QTimeEvt connectTimer_;
        QP::QTimeEvt backoffTimer_;
        ProgressSignal progress_{*this};
        connectivity::ExponentialBackoff backoffPolicy_;
        configuration::WifiConfiguration credentials_{};
        WifiConnectMode mode_{WifiConnectMode::persistent};
        std::uint8_t token_{0U};
        std::uint8_t verificationAttempts_{0U};
        bool radioStarted_{false};
    };
} // namespace runtime::actors
