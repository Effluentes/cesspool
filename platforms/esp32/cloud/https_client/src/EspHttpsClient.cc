#include <esp32/cloud/EspHttpsClient.hh>

#include <algorithm>
#include <memory>
#include <span>
#include <string_view>
#include <type_traits>

#include <esp_crt_bundle.h>
#include <esp_http_client.h>
#include <strings.h>

namespace esp32::cloud
{
    namespace
    {
        // Below the CloudSyncAO request timeout, so the worker is free again before a retry.
        constexpr int NETWORK_TIMEOUT_MS = 10'000;
        constexpr UBaseType_t WORKER_PRIORITY = 2U;

        class MutexLock final
        {
        public:
            explicit MutexLock(SemaphoreHandle_t mutex) noexcept : mutex_{mutex}
            {
                (void)xSemaphoreTake(mutex_, portMAX_DELAY);
            }
            ~MutexLock()
            {
                (void)xSemaphoreGive(mutex_);
            }
            MutexLock(MutexLock const &) = delete;
            MutexLock &operator=(MutexLock const &) = delete;

        private:
            SemaphoreHandle_t mutex_;
        };

        struct ClientDeleter
        {
            void operator()(esp_http_client_handle_t client) const noexcept
            {
                (void)esp_http_client_cleanup(client);
            }
        };
        using ClientHandle =
            std::unique_ptr<std::remove_pointer_t<esp_http_client_handle_t>, ClientDeleter>;

        // Appends to a null-terminated buffer; false when the text does not fit.
        [[nodiscard]] bool append(std::span<char> buffer, std::size_t &length, std::string_view text) noexcept
        {
            if (length + text.size() >= buffer.size())
            {
                return false;
            }
            std::copy(text.begin(), text.end(), buffer.begin() + static_cast<std::ptrdiff_t>(length));
            length += text.size();
            buffer[length] = '\0';
            return true;
        }
    } // namespace

    EspHttpsClient::EspHttpsClient(::observability::logs::LogEmitter logEmitter) noexcept
        : logger_(::observability::logs::scopes::HTTPS_CLIENT, logEmitter),
          mutex_(xSemaphoreCreateMutexStatic(&mutexControl_))
    {
    }

    void EspHttpsClient::setListener(::cloud::device_api::interface::HttpsListener &listener) noexcept
    {
        listener_ = &listener;
    }

    std::expected<void, EspHttpsClient::Error> EspHttpsClient::post(
        ::cloud::device_api::interface::HttpsRequest const &request) noexcept
    {
        // Defense in depth: esp_http_client would silently accept plain http://.
        if (!request.url.starts_with("https://"))
        {
            return std::unexpected(Error::notSupported);
        }

        if (worker_ == nullptr)
        {
            worker_ = xTaskCreateStatic(
                &EspHttpsClient::workerEntry,
                "https_client",
                workerStack_.size(),
                this,
                WORKER_PRIORITY,
                workerStack_.data(),
                &workerControl_);
            if (worker_ == nullptr)
            {
                return std::unexpected(Error::notSupported);
            }
        }

        const MutexLock lock{mutex_};
        if (busy_)
        {
            return std::unexpected(Error::busy);
        }

        std::size_t urlLength = 0U;
        std::size_t authorizationLength = 0U;
        std::size_t contentTypeLength = 0U;
        std::size_t acceptLength = 0U;
        bool fits = request.body.size() <= requestBody_.size() &&
                    append(url_, urlLength, request.url) &&
                    append(authorization_, authorizationLength, request.authorization) &&
                    append(requestContentType_, contentTypeLength, request.contentType);
        accept_.front() = '\0';
        for (const auto format : request.accept)
        {
            fits = fits && (acceptLength == 0U || append(accept_, acceptLength, ", ")) &&
                   append(accept_, acceptLength, format);
        }
        if (!fits)
        {
            logger_.error("HTTPS request does not fit the static buffers");
            return std::unexpected(Error::notSupported);
        }
        std::copy(request.body.begin(), request.body.end(), requestBody_.begin());
        requestSize_ = request.body.size();

        busy_ = true;
        requestGeneration_ = ++generation_;
        xTaskNotifyGive(worker_);
        return {};
    }

    void EspHttpsClient::cancel() noexcept
    {
        const MutexLock lock{mutex_};
        ++generation_;
    }

    void EspHttpsClient::workerEntry(void *context)
    {
        static_cast<EspHttpsClient *>(context)->runWorker();
    }

    void EspHttpsClient::runWorker() noexcept
    {
        for (;;)
        {
            (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            const auto result = exchange();

            // Delivering under the lock guarantees silence after cancel() has returned.
            const MutexLock lock{mutex_};
            busy_ = false;
            if (requestGeneration_ != generation_ || listener_ == nullptr)
            {
                continue;
            }
            if (result.has_value())
            {
                listener_->onResponse(*result);
            }
            else
            {
                listener_->onFailure(result.error());
            }
        }
    }

    std::expected<::cloud::device_api::interface::HttpsResponse, EspHttpsClient::Error> EspHttpsClient::exchange() noexcept
    {
        responseContentType_.front() = '\0';

        esp_http_client_config_t config{};
        config.url = url_.data();
        config.method = HTTP_METHOD_POST;
        config.timeout_ms = NETWORK_TIMEOUT_MS;
        config.disable_auto_redirect = true;
        config.crt_bundle_attach = esp_crt_bundle_attach;
        config.event_handler = &EspHttpsClient::onHttpEvent;
        config.user_data = this;

        const ClientHandle client{esp_http_client_init(&config)};
        if (client == nullptr ||
            esp_http_client_set_header(client.get(), "Content-Type", requestContentType_.data()) != ESP_OK ||
            esp_http_client_set_header(client.get(), "Accept", accept_.data()) != ESP_OK ||
            esp_http_client_set_header(client.get(), "Authorization", authorization_.data()) != ESP_OK)
        {
            return std::unexpected(Error::connectionFailed);
        }

        const auto requestLength = static_cast<int>(requestSize_);
        if (esp_http_client_open(client.get(), requestLength) != ESP_OK)
        {
            int tlsError = 0;
            int certificateFlags = 0;
            (void)esp_http_client_get_and_clear_last_tls_error(client.get(), &tlsError, &certificateFlags);
            logger_.warn(
                "HTTPS connection failed (tls={}, certificate={})",
                static_cast<std::int32_t>(tlsError),
                static_cast<std::int32_t>(certificateFlags));
            return std::unexpected(
                certificateFlags != 0 ? Error::certificateRejected : Error::connectionFailed);
        }
        if (esp_http_client_write(
                client.get(), reinterpret_cast<char const *>(requestBody_.data()), requestLength) !=
                requestLength ||
            esp_http_client_fetch_headers(client.get()) < 0)
        {
            return std::unexpected(Error::timeout);
        }

        // A completely filled buffer is treated as an oversized body.
        std::size_t received = 0U;
        while (received < responseBody_.size())
        {
            const int count = esp_http_client_read(
                client.get(),
                reinterpret_cast<char *>(responseBody_.data() + received),
                static_cast<int>(responseBody_.size() - received));
            if (count < 0)
            {
                return std::unexpected(Error::timeout);
            }
            if (count == 0)
            {
                break;
            }
            received += static_cast<std::size_t>(count);
        }
        if (received == responseBody_.size() || !esp_http_client_is_complete_data_received(client.get()))
        {
            logger_.warn("HTTPS response oversized or incomplete");
            return std::unexpected(Error::connectionFailed);
        }

        // Media type parameters such as "; charset=utf-8" are irrelevant for codec selection.
        std::string_view contentType{responseContentType_.data()};
        contentType = contentType.substr(0U, contentType.find_first_of("; "));
        return ::cloud::device_api::interface::HttpsResponse{
            .status = static_cast<std::uint16_t>(esp_http_client_get_status_code(client.get())),
            .contentType = contentType,
            .body = std::span{responseBody_}.first(received)};
    }

    esp_err_t EspHttpsClient::onHttpEvent(esp_http_client_event *event)
    {
        if (event->event_id == HTTP_EVENT_ON_HEADER && strcasecmp(event->header_key, "Content-Type") == 0)
        {
            auto &self = *static_cast<EspHttpsClient *>(event->user_data);
            std::size_t length = 0U;
            if (!append(self.responseContentType_, length, event->header_value))
            {
                self.responseContentType_.front() = '\0'; // Unknown format: rejected by the codec.
            }
        }
        return ESP_OK;
    }
} // namespace esp32::cloud
