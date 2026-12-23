#include <runtime/actors/cloud_sync_ao/CloudSyncAO.hh>

#include <runtime/actors/messaging/EventBus.hh>
#include <runtime/actors/messaging/TimeTicks.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string_view>
#include <utility>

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
        constexpr std::uint16_t HTTP_REDIRECTION = 300U;
        constexpr std::chrono::seconds FLAG_TICK = 1s;
        constexpr QP::QTimeEvtCtr FLAG_TICKS = toQpTicks(FLAG_TICK);
        constexpr std::chrono::milliseconds LOG_UPLOAD_INTERVAL = 5s;
        constexpr std::size_t REQUEST_BUFFER_SIZE = 128U;
        constexpr std::size_t MAX_RESPONSE_FORMATS = 4U;

        using configuration::rnd_flags::LogLevel;
        using observability::logs::Severity;

        [[nodiscard]] constexpr Severity toSeverity(LogLevel level) noexcept
        {
            return static_cast<Severity>(std::to_underlying(level));
        }

        // The cast above relies on equal numbers in rnd_flags.yaml and Severity.hh.
        static_assert(toSeverity(LogLevel::trace) == Severity::trace);
        static_assert(toSeverity(LogLevel::debug) == Severity::debug);
        static_assert(toSeverity(LogLevel::info) == Severity::info);
        static_assert(toSeverity(LogLevel::warn) == Severity::warn);
        static_assert(toSeverity(LogLevel::error) == Severity::error);
    } // namespace

    CloudSyncAO::CloudSyncAO(
        cloud::device_api::interface::HttpsClient &https,
        cloud::device_api::interface::PayloadCodec const &codec,
        security::entropy::interface::EntropySource &entropy,
        device::identity::DeviceId const &deviceId,
        configuration::settings::ServerUrl const &defaultServerUrl,
        observability::logs::LogEmitter logEmitter,
        observability::logs::interface::LogSource *logSource) noexcept
        : QP::QActive(Q_STATE_CAST(&CloudSyncAO::initial)),
          https_(https),
          codec_(codec),
          entropy_(entropy),
          logEmitter_(logEmitter),
          logger_(observability::logs::scopes::CLOUD_SYNC_AO, logEmitter),
          requestTimer_(this, std::to_underlying(Signals::CLOUD_REQUEST_TIMEOUT_SIG), 0U),
          pollTimer_(this, std::to_underlying(Signals::CLOUD_POLL_TIMEOUT_SIG), 0U),
          flagTimer_(this, std::to_underlying(Signals::RND_FLAGS_TICK_SIG), 0U),
          backoffPolicy_(INITIAL_BACKOFF, MAXIMUM_BACKOFF),
          defaultServerUrl_{defaultServerUrl},
          request_{.deviceId = deviceId, .knownRevision = 0U},
          logUpload_{logSource}
    {
    }

    // Listener callbacks run on the network task: decode there, then enqueue plain data.
    // A dropped event is recovered by requestTimer_.
    void CloudSyncAO::onResponse(cloud::device_api::interface::HttpsResponse const &response) noexcept
    {
        if (requestKind_.load() == RequestKind::logs)
        {
            const bool accepted = response.status >= HTTP_OK && response.status < HTTP_REDIRECTION;
            (void)(accepted
                       ? bus::tryPost<Signals::CLOUD_LOGS_ACCEPTED_SIG>(*this, nullptr, PROGRESS_MARGIN)
                       : bus::tryPost<Signals::CLOUD_REQUEST_FAILED_SIG>(*this, nullptr, PROGRESS_MARGIN));
            return;
        }
        if (response.status == HTTP_OK)
        {
            const auto decoded = codec_.decodeResponse(response.contentType, response.body);
            if (decoded.has_value())
            {
                (void)bus::tryPost<Signals::CLOUD_RESPONSE_SIG>(
                    *this,
                    nullptr,
                    PROGRESS_MARGIN,
                    [&decoded](CloudResponseEvt &evt) noexcept { evt.response = *decoded; });
                return;
            }
        }
        (void)bus::tryPost<Signals::CLOUD_REQUEST_FAILED_SIG>(*this, nullptr, PROGRESS_MARGIN);
    }

    void CloudSyncAO::onFailure(cloud::device_api::interface::HttpsError) noexcept
    {
        (void)bus::tryPost<Signals::CLOUD_REQUEST_FAILED_SIG>(*this, nullptr, PROGRESS_MARGIN);
    }

    bool CloudSyncAO::selectServer(ServerSelectedEvt const &server) noexcept
    {
        const auto baseUrl = server.url.empty() ? defaultServerUrl_.view() : server.url.view();
        const auto endpoint = cloud::device_api::makeConfigurationEndpoint(baseUrl);
        if (endpoint == endpoint_ && server.credential == credential_)
        {
            return false;
        }
        endpoint_ = endpoint;
        logsEndpoint_ = cloud::device_api::makeLogsEndpoint(baseUrl);
        // Flags and collected logs belong to the previous server.
        synchronizeFlags({});
        logUpload_.restart();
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

    bool CloudSyncAO::post(
        RequestKind kind,
        std::string_view url,
        std::string_view contentType,
        std::span<std::string_view const> accept,
        std::span<std::byte const> body) noexcept
    {
        requestKind_ = kind;
        const auto authorization = cloud::device_api::makeAuthorization(credential_);
        return https_
            .post(
                {.url = url,
                 .authorization = authorization.view(),
                 .contentType = contentType,
                 .accept = accept,
                 .body = body})
            .has_value();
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
        return post(
            RequestKind::configuration,
            endpoint_.view(),
            codec_.requestContentType(),
            std::span{formats}.first(formatCount),
            std::span{buffer}.first(*size));
    }

    void CloudSyncAO::synchronizeFlags(configuration::rnd_flags::FlagOverrides const &overrides) noexcept
    {
        if (flags_.synchronize(overrides))
        {
            applyFlags();
        }
        if (!flags_.counting())
        {
            flagTimer_.disarm();
        }
        else if (flagTimer_.currCtr() == 0U)
        {
            flagTimer_.armX(FLAG_TICKS, 0U);
        }
    }

    void CloudSyncAO::applyFlags() noexcept
    {
        using configuration::rnd_flags::FlagId;

        const auto level = configuration::rnd_flags::flagValue<FlagId::logLevel>(flags_);
        logEmitter_.setMinSeverity(toSeverity(level));

        logUpload_.setEnabled(configuration::rnd_flags::flagValue<FlagId::logUpload>(flags_));
        logger_.info(
            "R&D flags: log_level={} log_upload={}", std::to_underlying(level), logUpload_.enabled());
    }

    void CloudSyncAO::applyResponse(cloud::device_api::ConfigurationResponse const &response) noexcept
    {
        // Only the owner of the device may change its behavior.
        const bool owned = response.kind != cloud::device_api::ResponseKind::awaitingClaim;
        synchronizeFlags(owned ? response.flags : configuration::rnd_flags::FlagOverrides{});
        logUpload_.resume();
        if (!owned)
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
        if (response.kind == cloud::device_api::ResponseKind::configured && response.revision != request_.knownRevision)
        {
            logger_.info("Applying server configuration (revision={})", response.revision);
            pendingRevision_ = response.revision;
            pendingPreferences_ = response.preferences;
            bus::publish<Signals::CONFIG_CHANGED_SIG>(
                this,
                [&response](PreferencesEvt &evt) noexcept { evt.preferences = response.preferences; });
        }
    }

    void CloudSyncAO::confirmRevision(configuration::settings::UserPreferences const &persisted) noexcept
    {
        if (pendingRevision_ != 0U && persisted == pendingPreferences_)
        {
            request_.knownRevision = pendingRevision_;
            pendingRevision_ = 0U;
        }
    }

    // Long waits are split because one time event covers at most MAX_TIMER_DURATION.
    void CloudSyncAO::armPollTimer() noexcept
    {
        const auto limit = logUpload_.enabled() ? LOG_UPLOAD_INTERVAL : MAX_TIMER_DURATION;
        const auto step = std::clamp(waitRemaining_, QP_TICK_PERIOD, limit);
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
        applyFlags(); // Defaults from rnd_flags.yaml.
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

        case Signals::ACTOR_PROGRESS_SIG:
        {
            progress_.dispatch(e);
            return Q_HANDLED();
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
            confirmRevision(Q_EVT_CAST(PreferencesEvt)->preferences);
            return Q_HANDLED();
        }

        // Handled in every state: flags must expire without a server, too.
        case Signals::RND_FLAGS_TICK_SIG:
        {
            if (flags_.elapse(FLAG_TICK))
            {
                applyFlags();
            }
            if (flags_.counting())
            {
                flagTimer_.rearm(FLAG_TICKS);
            }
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
            confirmRevision(Q_EVT_CAST(PreferencesEvt)->preferences);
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
                if (logUpload_.prepareBatch())
                {
                    return tran(&CloudSyncAO::uploading);
                }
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

    // Returns to waiting with the rest of the poll interval. A failure here never delays or
    // disturbs configuration sync.
    Q_STATE_DEF(CloudSyncAO, uploading)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            const bool sent = post(
                RequestKind::logs,
                logsEndpoint_.view(),
                decltype(logUpload_)::CONTENT_TYPE,
                {},
                logUpload_.batch());
            requestTimer_.armX(sent ? REQUEST_TIMEOUT_TICKS : IMMEDIATE_TICKS, 0U);
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            requestTimer_.disarm();
            https_.cancel();
            return Q_HANDLED();
        }

        case Signals::CLOUD_LOGS_ACCEPTED_SIG:
        {
            logUpload_.confirmDelivery();
            return tran(&CloudSyncAO::waiting);
        }

        case Signals::CLOUD_REQUEST_FAILED_SIG:
        case Signals::CLOUD_REQUEST_TIMEOUT_SIG:
        {
            logger_.warn("Log upload failed");
            logUpload_.pause();
            return tran(&CloudSyncAO::waiting);
        }

        default:
        {
            return super(&CloudSyncAO::online);
        }
        }
    }
} // namespace runtime::actors
