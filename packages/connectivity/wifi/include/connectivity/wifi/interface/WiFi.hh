#pragma once

#include <cstdint>
#include <expected>
#include <string_view>

namespace connectivity::interface
{
    enum class WiFiError
    {
        INVALID_CREDENTIALS,
        NOT_STARTED,
        ALREADY_STARTED,
        ALREADY_CONNECTED,
        NOT_CONNECTED,
        OPERATION_FAILED
    };

    enum class WiFiDisconnectReason : std::uint8_t
    {
        AUTHENTICATION_FAILED,
        ACCESS_POINT_NOT_FOUND,
        CONNECTION_LOST,
        TIMEOUT,
        UNSPECIFIED
    };

    // Callbacks may arrive on any task; implementations must not block.
    class WiFiListener
    {
    public:
        virtual ~WiFiListener() = default;

        virtual void onIpAcquired() noexcept = 0;
        virtual void onDisconnected(WiFiDisconnectReason reason) noexcept = 0;
    };

    // Asynchronous station-mode port: calls only start an operation, results arrive
    // through WiFiListener. connect() replaces any previous association, and a loss
    // caused by connect(), disconnect() or stop() itself is not reported.
    class WiFi
    {
    public:
        virtual ~WiFi() = default;

        virtual void setListener(WiFiListener &listener) noexcept = 0;
        virtual std::expected<void, WiFiError> start() = 0;
        virtual std::expected<void, WiFiError> stop() = 0;
        virtual std::expected<void, WiFiError> connect(
            std::string_view ssid,
            std::string_view password) = 0;
        virtual std::expected<void, WiFiError> disconnect() = 0;
    };
}
