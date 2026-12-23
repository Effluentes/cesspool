#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>

namespace cloud::device_api::interface
{
    enum class HttpsError : std::uint8_t
    {
        notSupported,
        busy,
        connectionFailed,
        certificateRejected,
        timeout
    };

    struct HttpsRequest
    {
        std::string_view url{};
        // Value of the Authorization header. Secret: must never be logged.
        std::string_view authorization{};
        std::string_view contentType{};
        std::span<std::string_view const> accept{};
        std::span<std::byte const> body{};
    };

    struct HttpsResponse
    {
        std::uint16_t status{0U};
        std::string_view contentType{};
        std::span<std::byte const> body{};
    };

    // Callbacks may arrive on any task; arguments are valid only during the call.
    class HttpsListener
    {
    public:
        virtual ~HttpsListener() = default;

        virtual void onResponse(HttpsResponse const &response) noexcept = 0;
        virtual void onFailure(HttpsError error) noexcept = 0;
    };

    // Contract for every platform adapter:
    // - Refuses anything but https://; the server certificate is always verified.
    // - Never follows redirects, so the authorization cannot reach another host.
    // - post() copies the request and returns immediately; one request may be in flight.
    // - No callback is delivered for a request after cancel() returns.
    class HttpsClient
    {
    public:
        virtual ~HttpsClient() = default;

        virtual void setListener(HttpsListener &listener) noexcept = 0;
        [[nodiscard]] virtual std::expected<void, HttpsError> post(HttpsRequest const &request) noexcept = 0;
        virtual void cancel() noexcept = 0;
    };
} // namespace cloud::device_api::interface
