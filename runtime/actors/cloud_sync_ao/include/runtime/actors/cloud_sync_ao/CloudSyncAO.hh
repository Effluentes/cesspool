#pragma once

#include <cloud/configuration_sync/Authorization.hh>
#include <cloud/configuration_sync/Endpoint.hh>
#include <cloud/configuration_sync/Messages.hh>
#include <cloud/configuration_sync/interface/HttpsClient.hh>
#include <cloud/configuration_sync/interface/PayloadCodec.hh>
#include <connectivity/provisioning/interface/EntropySource.hh>
#include <observability/logs/Logger.hh>
#include <observability/logs/Scopes.hh>
#include <runtime/actors/common/Events.hh>
#include <runtime/actors/common/ExponentialBackoff.hh>

#include <chrono>
#include <cstdint>
#include <qpcpp.hpp>

namespace runtime::actors
{
    // Pulls user configuration from the server while the link is up and the device is
    // configured. Without a server address or credential it stays offline.
    // Every request is authenticated on its own; no session is trusted.
    // Settings are only proposed through CONFIG_CHANGED_SIG; a revision counts
    // as applied after SystemAO confirms persistence with CONFIG_LOADED_SIG.
    class CloudSyncAO final : public QP::QActive, public cloud::interface::HttpsListener
    {
    public:
        CloudSyncAO(
            cloud::interface::HttpsClient &https,
            cloud::interface::PayloadCodec const &codec,
            connectivity::interface::EntropySource &entropy,
            cloud::DeviceId const &deviceId,
            configuration::ServerUrl const &defaultServerUrl,
            observability::logs::LogEmitter logEmitter = {}) noexcept;

        CloudSyncAO(CloudSyncAO const &) = delete;
        CloudSyncAO &operator=(CloudSyncAO const &) = delete;
        CloudSyncAO(CloudSyncAO &&) = delete;
        CloudSyncAO &operator=(CloudSyncAO &&) = delete;

        void onResponse(cloud::interface::HttpsResponse const &response) noexcept override;
        void onFailure(cloud::interface::HttpsError error) noexcept override;

    private:
        Q_STATE_DECL(initial);
        Q_STATE_DECL(supervising);
        Q_STATE_DECL(offline);
        Q_STATE_DECL(online);
        Q_STATE_DECL(fetching);
        Q_STATE_DECL(waiting);

        // True when the server or our identity changed, which voids everything learned so far.
        [[nodiscard]] bool selectServer(ServerSelectedEvt const &server) noexcept;
        [[nodiscard]] bool readyForSync() const noexcept;
        [[nodiscard]] bool sendRequest() noexcept;
        void applyResponse(cloud::ConfigurationResponse const &response) noexcept;
        void confirmRevision(ConfigurationSettingsEvt const &settings) noexcept;
        void armPollTimer() noexcept;
        QP::QState retryLater() noexcept;

        cloud::interface::HttpsClient &https_;
        cloud::interface::PayloadCodec const &codec_;
        connectivity::interface::EntropySource &entropy_;
        observability::logs::Logger logger_;
        QP::QTimeEvt requestTimer_;
        QP::QTimeEvt pollTimer_;
        ExponentialBackoff backoffPolicy_;

        configuration::ServerUrl defaultServerUrl_;
        cloud::EndpointUrl endpoint_{};
        configuration::DeviceCredential credential_{};
        cloud::ConfigurationRequest request_{};
        cloud::RemoteSettings pendingSettings_{};
        std::uint32_t pendingRevision_{0U};
        std::chrono::milliseconds waitRemaining_{0};
        bool linkUp_{false};
        bool deviceConfigured_{false};
        bool claimShown_{false};
    };
} // namespace runtime::actors
