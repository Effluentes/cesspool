#include "runtime/actors/cloud_sync_ao/CloudSyncAO.hh"

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string_view>
#include <utility>
#include <runtime/actors/common/EventBus.hh>
#include <runtime/actors/common/TimeTicks.hh>

namespace runtime::actors
{
    namespace
    {
        using namespace std::chrono_literals;

        constexpr QP::QTimeEvtCtr REQUEST_TIMEOUT_TICKS = toQpTicks(30s);
        constexpr QP::QTimeEvtCtr IMMEDIATE_TICKS = toQpTicks(1ms);
        constexpr auto INITIAL_BACKOFF = 2s;
        constexpr auto MAXIMUM_BACKOFF = 5min;
        constexpr std::uint16_t MINIMUM_POLL_SECONDS = 2U;
        constexpr std::uint16_t MAXIMUM_POLL_SECONDS = 3600U;
        constexpr std::uint16_t HTTP_OK = 200U;
        constexpr std::size_t REQUEST_BUFFER_SIZE = 128U;
        constexpr std::size_t MAX_RESPONSE_FORMATS = 4U;
    } // namespace

    CloudSyncAO::CloudSyncAO(
        cloud::interface::HttpsClient &https,
        cloud::interface::PayloadCodec const &codec,
        connectivity::interface::EntropySource &entropy,
        cloud::DeviceId const &deviceId,
        configuration::ServerUrl const &defaultServerUrl,
        observability::logs::LogEmitter logEmitter) noexcept
        : QP::QActive(Q_STATE_CAST(&CloudSyncAO::initial)),
          https_(https),
          codec_(codec),
          entropy_(entropy),
          logger_(observability::logs::scopes::CLOUD_SYNC_AO, logEmitter),
          requestTimer_(this, std::to_underlying(Signals::CLOUD_REQUEST_TIMEOUT_SIG), 0U),
          pollTimer_(this, std::to_underlying(Signals::CLOUD_POLL_TIMEOUT_SIG), 0U),
          backoffPolicy_(INITIAL_BACKOFF, MAXIMUM_BACKOFF),
          defaultServerUrl_{defaultServerUrl},
          request_{.deviceId = deviceId, .knownRevision = 0U}
    {
    }

    // Listener callbacks run on the network task: decode there, then enqueue plain data.
    // A dropped event is recovered by requestTimer_.
    void CloudSyncAO::onResponse(cloud::interface::HttpsResponse const &response) noexcept
    {
        if (response.status == HTTP_OK)
        {
            const auto decoded = codec_.decodeResponse(response.contentType, response.body);
            if (decoded.has_value())
            {
                (void)bus::tryPost<Signals::CLOUD_RESPONSE_SIG>(
                    *this,
                    nullptr,
                    0U,
                    [&decoded](CloudResponseEvt &evt) noexcept { evt.response = *decoded; });
                return;
            }
        }
        (void)bus::tryPost<Signals::CLOUD_REQUEST_FAILED_SIG>(*this, nullptr, 0U);
    }

    void CloudSyncAO::onFailure(cloud::interface::HttpsError) noexcept
    {
        (void)bus::tryPost<Signals::CLOUD_REQUEST_FAILED_SIG>(*this, nullptr, 0U);
    }

    bool CloudSyncAO::selectServer(ServerSelectedEvt const &server) noexcept
    {
        const auto endpoint = cloud::makeConfigurationEndpoint(
            server.url.empty() ? defaultServerUrl_.view() : server.url.view());
        if (endpoint == endpoint_ && server.credential == credential_)
        {
            return false;
        }
        endpoint_ = endpoint;
        credential_ = server.credential;
        // Revisions of different servers are not comparable.
        request_.knownRevision = 0U;
        pendingRevision_ = 0U;
        if (endpoint_.empty())
        {
            logger_.info("No server address; configuration sync disabled");
        }
        return true;
    }

    bool CloudSyncAO::readyForSync() const noexcept
    {
        return linkUp_ && deviceConfigured_ && !endpoint_.empty() && !credential_.empty();
    }

    bool CloudSyncAO::sendRequest() noexcept
    {
        std::array<std::byte, REQUEST_BUFFER_SIZE> buffer{};
        const auto size = codec_.encodeRequest(request_, buffer);
        if (!size.has_value())
        {
            logger_.error("Configuration request encoding failed");
            return false;
        }

        std::array<std::string_view, MAX_RESPONSE_FORMATS> formats{};
        const auto formatCount = codec_.acceptedContentTypes(formats);
        const auto authorization = cloud::makeAuthorization(credential_);
        const cloud::interface::HttpsRequest request{
            .url = endpoint_.view(),
            .authorization = authorization.view(),
            .contentType = codec_.requestContentType(),
            .accept = std::span{formats}.first(formatCount),
            .body = std::span{buffer}.first(*size)};
        return https_.post(request).has_value();
    }

    void CloudSyncAO::applyResponse(cloud::ConfigurationResponse const &response) noexcept
    {
        if (response.kind == cloud::ResponseKind::awaitingClaim)
        {
            // Repeated on every poll, so a claim missed by a busy display is shown later.
            claimShown_ = true;
            bus::publish<Signals::DISPLAY_DEVICE_CLAIM_SIG>(
                this, [&response](DeviceClaimEvt &evt) noexcept { evt.code = response.claimCode; });
            return;
        }

        if (claimShown_)
        {
            claimShown_ = false;
            bus::publish<Signals::DISPLAY_DEVICE_CLAIMED_SIG>(this);
        }
        if (response.kind == cloud::ResponseKind::configured && response.revision != request_.knownRevision)
        {
            logger_.info("Applying server configuration (revision={})", response.revision);
            pendingRevision_ = response.revision;
            pendingSettings_ = response.settings;
            bus::publish<Signals::CONFIG_CHANGED_SIG>(
                this,
                [&response](ConfigurationSettingsEvt &evt) noexcept
                {
                    evt.language = response.settings.language;
                    evt.screensaverScreen = response.settings.screensaverScreen;
                    evt.homeScreen = response.settings.homeScreen;
                });
        }
    }

    void CloudSyncAO::confirmRevision(ConfigurationSettingsEvt const &settings) noexcept
    {
        const cloud::RemoteSettings persisted{
            .language = settings.language,
            .screensaverScreen = settings.screensaverScreen,
            .homeScreen = settings.homeScreen};
        if (pendingRevision_ != 0U && persisted == pendingSettings_)
        {
            request_.knownRevision = pendingRevision_;
            pendingRevision_ = 0U;
        }
    }

    // Long waits are split because one time event covers at most MAX_TIMER_DURATION.
    void CloudSyncAO::armPollTimer() noexcept
    {
        const auto step = std::clamp(waitRemaining_, QP_TICK_PERIOD, MAX_TIMER_DURATION);
        waitRemaining_ -= step;
        pollTimer_.rearm(clampToQpTicks(step));
    }

    QP::QState CloudSyncAO::retryLater() noexcept
    {
        waitRemaining_ = backoffPolicy_.next(entropy_.next());
        logger_.warn(
            "Configuration sync failed; retrying in {} ms",
            static_cast<std::uint32_t>(waitRemaining_.count()));
        return tran(&CloudSyncAO::waiting);
    }

    Q_STATE_DEF(CloudSyncAO, initial)
    {
        (void)e;
        https_.setListener(*this);
        bus::subscribe<Signals::NET_LINK_UP_SIG>(*this);
        bus::subscribe<Signals::NET_LINK_DOWN_SIG>(*this);
        bus::subscribe<Signals::SERVER_SELECTED_SIG>(*this);
        bus::subscribe<Signals::CONFIG_LOADED_SIG>(*this);
        logger_.info("Initializing CloudSyncAO");
        return tran(&CloudSyncAO::supervising);
    }

    Q_STATE_DEF(CloudSyncAO, supervising)
    {
        switch (e->sig)
        {
        case Q_INIT_SIG:
        {
            return tran(&CloudSyncAO::offline);
        }

        case Signals::NET_LINK_DOWN_SIG:
        {
            linkUp_ = false;
            return tran(&CloudSyncAO::offline);
        }

        case Signals::SERVER_SELECTED_SIG:
        {
            // CONFIG_LOADED_SIG follows and brings the actor back online if it is ready.
            if (selectServer(*Q_EVT_CAST(ServerSelectedEvt)))
            {
                return tran(&CloudSyncAO::offline);
            }
            return Q_HANDLED();
        }

        case Signals::CONFIG_LOADED_SIG:
        {
            deviceConfigured_ = true;
            confirmRevision(*Q_EVT_CAST(ConfigurationSettingsEvt));
            return Q_HANDLED();
        }

        default:
        {
            return super(&QP::QHsm::top);
        }
        }
    }

    Q_STATE_DEF(CloudSyncAO, offline)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            logger_.info("State: OFFLINE");
            return Q_HANDLED();
        }

        case Signals::NET_LINK_UP_SIG:
        {
            linkUp_ = true;
            if (readyForSync())
            {
                return tran(&CloudSyncAO::online);
            }
            return Q_HANDLED();
        }

        case Signals::CONFIG_LOADED_SIG:
        {
            deviceConfigured_ = true;
            confirmRevision(*Q_EVT_CAST(ConfigurationSettingsEvt));
            if (readyForSync())
            {
                return tran(&CloudSyncAO::online);
            }
            return Q_HANDLED();
        }

        default:
        {
            return super(&CloudSyncAO::supervising);
        }
        }
    }

    Q_STATE_DEF(CloudSyncAO, online)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            logger_.info("State: ONLINE");
            backoffPolicy_.reset();
            return Q_HANDLED();
        }

        case Q_INIT_SIG:
        {
            return tran(&CloudSyncAO::fetching);
        }

        default:
        {
            return super(&CloudSyncAO::supervising);
        }
        }
    }

    Q_STATE_DEF(CloudSyncAO, fetching)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            // An entry action cannot transition, so a synchronous failure expires at once.
            requestTimer_.armX(sendRequest() ? REQUEST_TIMEOUT_TICKS : IMMEDIATE_TICKS, 0U);
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            requestTimer_.disarm();
            https_.cancel();
            return Q_HANDLED();
        }

        case Signals::CLOUD_RESPONSE_SIG:
        {
            auto const &response = Q_EVT_CAST(CloudResponseEvt)->response;
            applyResponse(response);
            backoffPolicy_.reset();
            waitRemaining_ = std::chrono::seconds{
                std::clamp(response.pollSeconds, MINIMUM_POLL_SECONDS, MAXIMUM_POLL_SECONDS)};
            return tran(&CloudSyncAO::waiting);
        }

        case Signals::CLOUD_REQUEST_FAILED_SIG:
        case Signals::CLOUD_REQUEST_TIMEOUT_SIG:
        {
            return retryLater();
        }

        default:
        {
            return super(&CloudSyncAO::online);
        }
        }
    }

    Q_STATE_DEF(CloudSyncAO, waiting)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            armPollTimer();
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            pollTimer_.disarm();
            return Q_HANDLED();
        }

        case Signals::CLOUD_POLL_TIMEOUT_SIG:
        {
            if (waitRemaining_ > 0ms)
            {
                armPollTimer();
                return Q_HANDLED();
            }
            return tran(&CloudSyncAO::fetching);
        }

        default:
        {
            return super(&CloudSyncAO::online);
        }
        }
    }
} // namespace runtime::actors
