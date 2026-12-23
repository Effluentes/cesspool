#pragma once

#include <cloud/device_api/interface/HttpsClient.hh>
#include <observability/logs/Logger.hh>
#include <observability/logs/Scopes.hh>

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>

#include <esp_err.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

struct esp_http_client_event;

namespace esp32::cloud
{
    // HTTPS adapter over esp_http_client. The blocking exchange runs on a private worker task.
    class EspHttpsClient final : public ::cloud::device_api::interface::HttpsClient
    {
    public:
        using Error = ::cloud::device_api::interface::HttpsError;

        explicit EspHttpsClient(::observability::logs::LogEmitter logEmitter = {}) noexcept;

        EspHttpsClient(EspHttpsClient const &) = delete;
        EspHttpsClient &operator=(EspHttpsClient const &) = delete;

        void setListener(::cloud::device_api::interface::HttpsListener &listener) noexcept override;
        [[nodiscard]] std::expected<void, Error> post(
            ::cloud::device_api::interface::HttpsRequest const &request) noexcept override;
        // A cancelled exchange still occupies the worker until it ends; post() returns BUSY
        // for that time.
        void cancel() noexcept override;

    private:
        static constexpr std::size_t WORKER_STACK_SIZE = 9216U; // TLS handshake
        static constexpr std::size_t MAX_URL_LENGTH = 255U;
        static constexpr std::size_t MAX_AUTHORIZATION_LENGTH = 127U;
        static constexpr std::size_t MAX_REQUEST_SIZE = 2048U; // One batch of logs
        static constexpr std::size_t MAX_RESPONSE_SIZE = 1024U;
        static constexpr std::size_t MAX_CONTENT_TYPE_LENGTH = 64U;
        static constexpr std::size_t MAX_ACCEPT_LENGTH = 192U;

        static void workerEntry(void *context);
        static esp_err_t onHttpEvent(esp_http_client_event *event);

        void runWorker() noexcept;
        [[nodiscard]] std::expected<::cloud::device_api::interface::HttpsResponse, Error> exchange() noexcept;

        ::observability::logs::Logger logger_;
        ::cloud::device_api::interface::HttpsListener *listener_{nullptr};

        TaskHandle_t worker_{nullptr};
        StaticTask_t workerControl_{};
        std::array<StackType_t, WORKER_STACK_SIZE> workerStack_{};

        // Held only for bookkeeping and result delivery, never during network I/O.
        StaticSemaphore_t mutexControl_{};
        SemaphoreHandle_t mutex_;
        std::uint32_t generation_{0U};
        std::uint32_t requestGeneration_{0U};
        bool busy_{false};

        // Owned by post() while idle and by the worker while busy_.
        std::array<char, MAX_URL_LENGTH + 1U> url_{};
        std::array<char, MAX_AUTHORIZATION_LENGTH + 1U> authorization_{};
        std::array<std::byte, MAX_REQUEST_SIZE> requestBody_{};
        std::size_t requestSize_{0U};
        std::array<char, MAX_CONTENT_TYPE_LENGTH + 1U> requestContentType_{};
        std::array<char, MAX_ACCEPT_LENGTH + 1U> accept_{};
        std::array<std::byte, MAX_RESPONSE_SIZE> responseBody_{};
        std::array<char, MAX_CONTENT_TYPE_LENGTH + 1U> responseContentType_{};
    };
} // namespace esp32::cloud
