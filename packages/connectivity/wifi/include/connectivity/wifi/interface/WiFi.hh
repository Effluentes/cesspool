#pragma once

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

    class WiFi
    {
    public:
        virtual ~WiFi() = default;

        virtual std::expected<void, WiFiError> start() = 0;
        virtual std::expected<void, WiFiError> stop() = 0;
        virtual std::expected<void, WiFiError> connect(
            std::string_view ssid,
            std::string_view password) = 0;
        virtual std::expected<void, WiFiError> disconnect() = 0;
    };
}
