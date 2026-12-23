#include <esp32/connectivity/WiFiStation.hh>

#include <algorithm>
#include <utility>

#include <esp_timer.h>
#include <esp_wifi.h>

namespace esp32::connectivity
{
    namespace
    {
        using ::connectivity::wifi::interface::WiFiDisconnectReason;

        // A disconnect event that has not arrived by now is not coming.
        constexpr std::int64_t DISCONNECT_GRACE_US = 3'000'000;

        class CriticalSection final
        {
        public:
            explicit CriticalSection(portMUX_TYPE &lock) noexcept : lock_{lock}
            {
                taskENTER_CRITICAL(&lock_);
            }
            ~CriticalSection()
            {
                taskEXIT_CRITICAL(&lock_);
            }
            CriticalSection(CriticalSection const &) = delete;
            CriticalSection &operator=(CriticalSection const &) = delete;

        private:
            portMUX_TYPE &lock_;
        };

        [[nodiscard]] WiFiDisconnectReason toDisconnectReason(std::uint8_t reason) noexcept
        {
            switch (reason)
            {
            case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
            case WIFI_REASON_HANDSHAKE_TIMEOUT:
            case WIFI_REASON_AUTH_FAIL:
            case WIFI_REASON_MIC_FAILURE:
                return WiFiDisconnectReason::authenticationFailed;
            case WIFI_REASON_NO_AP_FOUND:
            case WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY:
            case WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD:
            case WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD:
                return WiFiDisconnectReason::accessPointNotFound;
            default:
                return WiFiDisconnectReason::unspecified;
            }
        }
    } // namespace

    void WiFiStation::setListener(::connectivity::wifi::interface::WiFiListener &listener) noexcept
    {
        listener_ = &listener;
    }

    // Every step is remembered, so a failed bring-up can be retried from where it stopped.
    esp_err_t WiFiStation::initializeDriver() noexcept
    {
        if (netif_ == nullptr)
        {
            if (const auto result = esp_netif_init(); result != ESP_OK)
            {
                return result;
            }
            const auto loopResult = esp_event_loop_create_default();
            if (loopResult != ESP_OK && loopResult != ESP_ERR_INVALID_STATE)
            {
                return loopResult;
            }
            netif_ = esp_netif_create_default_wifi_sta();
            if (netif_ == nullptr)
            {
                return ESP_ERR_NO_MEM;
            }
        }

        if (!driverInitialized_)
        {
            wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
            config.nvs_enable = 0; // The driver must not keep its own copy of credentials.
            if (const auto result = esp_wifi_init(&config); result != ESP_OK)
            {
                return result;
            }
            driverInitialized_ = true;
        }

        if (!handlersRegistered_)
        {
            constexpr std::array<std::pair<esp_event_base_t const *, std::int32_t>, 3U> EVENTS{{
                {&WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED},
                {&IP_EVENT, IP_EVENT_STA_GOT_IP},
                {&IP_EVENT, IP_EVENT_STA_LOST_IP}}};
            for (auto const &[base, id] : EVENTS)
            {
                // Registering the same handler again only replaces its argument.
                const auto result = esp_event_handler_register(*base, id, &WiFiStation::handleEvent, this);
                if (result != ESP_OK)
                {
                    return result;
                }
            }
            handlersRegistered_ = true;
        }

        if (const auto result = esp_wifi_set_storage(WIFI_STORAGE_RAM); result != ESP_OK)
        {
            return result;
        }
        if (const auto result = esp_wifi_set_mode(WIFI_MODE_STA); result != ESP_OK)
        {
            return result;
        }
        return esp_wifi_start();
    }

    std::expected<void, WiFiStation::Error> WiFiStation::start()
    {
        if (started_)
        {
            return {};
        }
        if (const auto result = initializeDriver(); result != ESP_OK)
        {
            logger_.error("Wi-Fi driver start failed (err={})", static_cast<std::int32_t>(result));
            return std::unexpected(Error::operationFailed);
        }
        started_ = true;
        return {};
    }

    std::expected<void, WiFiStation::Error> WiFiStation::stop()
    {
        if (!started_)
        {
            return std::unexpected(Error::notStarted);
        }
        (void)disconnect();
        if (esp_wifi_stop() != ESP_OK)
        {
            return std::unexpected(Error::operationFailed);
        }
        started_ = false;
        const CriticalSection guard{lock_};
        state_ = State::idle;
        return {};
    }

    std::expected<void, WiFiStation::Error> WiFiStation::connect(
        std::string_view ssid, std::string_view password)
    {
        if (!started_)
        {
            return std::unexpected(Error::notStarted);
        }

        Credentials credentials{};
        if (ssid.empty() || ssid.size() > credentials.ssid.size() ||
            password.size() > credentials.password.size())
        {
            return std::unexpected(Error::invalidCredentials);
        }
        const auto toByte = [](char ch) noexcept { return static_cast<std::uint8_t>(ch); };
        std::ranges::transform(ssid, credentials.ssid.begin(), toByte);
        std::ranges::transform(password, credentials.password.begin(), toByte);
        credentials.open = password.empty();

        const auto now = esp_timer_get_time();
        bool connectNow = false;
        bool requestDisconnect = false;
        {
            const CriticalSection guard{lock_};
            pending_ = credentials;
            switch (state_)
            {
            case State::connecting:
            case State::connected:
                state_ = State::replacing;
                disconnectRequestedUs_ = now;
                requestDisconnect = true;
                break;
            case State::replacing:
            case State::leaving:
                connectNow = now - disconnectRequestedUs_ > DISCONNECT_GRACE_US;
                state_ = connectNow ? State::connecting : State::replacing;
                break;
            case State::idle:
            default:
                state_ = State::connecting;
                connectNow = true;
                break;
            }
        }

        if (requestDisconnect && esp_wifi_disconnect() != ESP_OK)
        {
            const CriticalSection guard{lock_};
            state_ = State::connecting;
            connectNow = true;
        }
        if (connectNow && !connectPending())
        {
            return std::unexpected(Error::operationFailed);
        }
        return {};
    }

    std::expected<void, WiFiStation::Error> WiFiStation::disconnect()
    {
        bool requestDisconnect = false;
        {
            const CriticalSection guard{lock_};
            requestDisconnect = state_ == State::connecting || state_ == State::connected;
            if (requestDisconnect)
            {
                disconnectRequestedUs_ = esp_timer_get_time();
            }
            if (state_ != State::idle)
            {
                state_ = State::leaving;
            }
        }
        if (requestDisconnect && esp_wifi_disconnect() != ESP_OK)
        {
            return std::unexpected(Error::operationFailed);
        }
        return {};
    }

    // Precondition: state_ is `connecting`. Leaves `idle` behind on failure.
    bool WiFiStation::connectPending() noexcept
    {
        wifi_config_t config{};
        {
            const CriticalSection guard{lock_};
            std::copy(pending_.ssid.begin(), pending_.ssid.end(), config.sta.ssid);
            std::copy(pending_.password.begin(), pending_.password.end(), config.sta.password);
            // Refuse to send a protected network's password over weaker security.
            config.sta.threshold.authmode = pending_.open ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA2_PSK;
        }
        config.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
        config.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
        config.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
        config.sta.pmf_cfg.capable = true;

        auto result = esp_wifi_set_config(WIFI_IF_STA, &config);
        if (result == ESP_OK)
        {
            result = esp_wifi_connect();
        }
        if (result != ESP_OK)
        {
            logger_.error("Wi-Fi connect request failed (err={})", static_cast<std::int32_t>(result));
            const CriticalSection guard{lock_};
            state_ = State::idle;
            return false;
        }
        return true;
    }

    void WiFiStation::handleEvent(void *context, esp_event_base_t base, std::int32_t id, void *data)
    {
        auto &self = *static_cast<WiFiStation *>(context);
        if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED)
        {
            self.onDriverDisconnected(static_cast<wifi_event_sta_disconnected_t const *>(data)->reason);
        }
        else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP)
        {
            self.onDriverGotIp();
        }
        else if (base == IP_EVENT && id == IP_EVENT_STA_LOST_IP)
        {
            self.onDriverLostIp();
        }
    }

    void WiFiStation::onDriverDisconnected(std::uint8_t reason) noexcept
    {
        bool connectNow = false;
        bool report = false;
        auto reported = toDisconnectReason(reason);
        {
            const CriticalSection guard{lock_};
            switch (state_)
            {
            case State::replacing:
                state_ = State::connecting;
                connectNow = true;
                break;
            case State::connecting:
                // A late echo of our own disconnect request; the attempt is still running.
                if (reason != WIFI_REASON_ASSOC_LEAVE)
                {
                    state_ = State::idle;
                    report = true;
                }
                break;
            case State::connected:
                state_ = State::idle;
                reported = WiFiDisconnectReason::connectionLost;
                report = true;
                break;
            case State::idle:
            case State::leaving:
            default:
                state_ = State::idle;
                break;
            }
        }

        if (report)
        {
            logger_.warn("Wi-Fi disconnected (driver reason={})", reason);
        }
        if (connectNow && !connectPending())
        {
            reported = WiFiDisconnectReason::unspecified;
            report = true;
        }
        if (report && listener_ != nullptr)
        {
            listener_->onDisconnected(reported);
        }
    }

    // Raised minutes after the address disappeared, so it may belong to an earlier link.
    void WiFiStation::onDriverLostIp() noexcept
    {
        bool connected = false;
        {
            const CriticalSection guard{lock_};
            connected = state_ == State::connected;
        }
        if (connected)
        {
            // An association without an address is useless: force a reported disconnect.
            (void)esp_wifi_disconnect();
        }
    }

    void WiFiStation::onDriverGotIp() noexcept
    {
        bool report = false;
        {
            const CriticalSection guard{lock_};
            if (state_ == State::connecting)
            {
                state_ = State::connected;
                report = true;
            }
        }
        if (report && listener_ != nullptr)
        {
            listener_->onIpAcquired();
        }
    }
} // namespace esp32::connectivity
