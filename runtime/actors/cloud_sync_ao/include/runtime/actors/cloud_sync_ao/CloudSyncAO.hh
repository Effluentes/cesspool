#pragma once

#include <cloud/device_api/Authorization.hh>
#include <cloud/device_api/Endpoint.hh>
#include <cloud/device_api/Messages.hh>
#include <cloud/device_api/interface/HttpsClient.hh>
#include <cloud/device_api/interface/PayloadCodec.hh>
#include <configuration/rnd_flags/DeviceFlags.hh>
#include <foundation/core/ExponentialBackoff.hh>
#include <observability/logs/LogUploadQueue.hh>
#include <observability/logs/Logger.hh>
#include <observability/logs/Scopes.hh>
#include <observability/logs/interface/LogSource.hh>
#include <runtime/actors/messaging/Events.hh>
#include <runtime/actors/messaging/ProgressSignal.hh>
#include <runtime/actors/messaging/Signals.hh>
#include <security/entropy/interface/EntropySource.hh>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include <qpcpp.hpp>

namespace runtime::actors
{
    // Pulls user configuration from the server while the link is up and the device is
    // configured. Without a server address or credential it stays offline.
    // Every request is authenticated on its own; no session is trusted.
    // Preferences are only proposed through CONFIG_CHANGED_SIG; a revision counts
    // as applied after SystemAO confirms persistence with CONFIG_LOADED_SIG.
    // R&D flags from the server are applied here and never stored. While log_upload is on, logs
    // are sent between two polls.
    class CloudSyncAO final : public QP::QActive, public cloud::device_api::interface::HttpsListener
    {
    public:
        CloudSyncAO(
            cloud::device_api::interface::HttpsClient &https,
            cloud::device_api::interface::PayloadCodec const &codec,
            security::entropy::interface::EntropySource &entropy,
            device::identity::DeviceId const &deviceId,
            configuration::settings::ServerUrl const &defaultServerUrl,
            observability::logs::LogEmitter logEmitter = {},
            observability::logs::interface::LogSource *logSource = nullptr) noexcept;

        CloudSyncAO(CloudSyncAO const &) = delete;
        CloudSyncAO &operator=(CloudSyncAO const &) = delete;
        CloudSyncAO(CloudSyncAO &&) = delete;
        CloudSyncAO &operator=(CloudSyncAO &&) = delete;

        void onResponse(cloud::device_api::interface::HttpsResponse const &response) noexcept override;
        void onFailure(cloud::device_api::interface::HttpsError error) noexcept override;

        void startProgress(ProgressSignal::Callback callback) noexcept { progress_.start(callback); }

    private:
        static constexpr std::size_t LOG_BATCH_SIZE = 2048U;

        enum class RequestKind : std::uint8_t
        {
            configuration,
            logs
        };

        Q_STATE_DECL(initial);
        Q_STATE_DECL(supervising);
        Q_STATE_DECL(offline);
        Q_STATE_DECL(online);
        Q_STATE_DECL(fetching);
        Q_STATE_DECL(waiting);
        Q_STATE_DECL(uploading);

        // True when the server or our identity changed, which voids everything learned so far.
        [[nodiscard]] bool selectServer(ServerSelectedEvt const &server) noexcept;
        [[nodiscard]] bool readyForSync() const noexcept;
        [[nodiscard]] bool post(
            RequestKind kind,
            std::string_view url,
            std::string_view contentType,
            std::span<std::string_view const> accept,
            std::span<std::byte const> body) noexcept;
        [[nodiscard]] bool sendRequest() noexcept;
        void synchronizeFlags(configuration::rnd_flags::FlagOverrides const &overrides) noexcept;
        void applyFlags() noexcept;
        void applyResponse(cloud::device_api::ConfigurationResponse const &response) noexcept;
        void confirmRevision(configuration::settings::UserPreferences const &persisted) noexcept;
        void armPollTimer() noexcept;
        QP::QState retryLater() noexcept;

        cloud::device_api::interface::HttpsClient &https_;
        cloud::device_api::interface::PayloadCodec const &codec_;
        security::entropy::interface::EntropySource &entropy_;
        observability::logs::LogEmitter logEmitter_;
        observability::logs::Logger logger_;
        QP::QTimeEvt requestTimer_;
        QP::QTimeEvt pollTimer_;
        QP::QTimeEvt flagTimer_;
        ProgressSignal progress_{*this};
        foundation::core::ExponentialBackoff backoffPolicy_;

        configuration::settings::ServerUrl defaultServerUrl_;
        cloud::device_api::EndpointUrl endpoint_{};
        cloud::device_api::EndpointUrl logsEndpoint_{};
        device::identity::DeviceCredential credential_{};
        cloud::device_api::ConfigurationRequest request_{};
        configuration::settings::UserPreferences pendingPreferences_{};
        std::uint32_t pendingRevision_{0U};
        std::chrono::milliseconds waitRemaining_{0};
        // Read by the network task to interpret the response.
        std::atomic<RequestKind> requestKind_{RequestKind::configuration};

        configuration::rnd_flags::DeviceFlags flags_{};
        observability::logs::LogUploadQueue<LOG_BATCH_SIZE> logUpload_;
        bool linkUp_{false};
        bool deviceConfigured_{false};
        bool claimShown_{false};
    };
} // namespace runtime::actors
