#pragma once

#include <connectivity/wifi/interface/WiFi.hh>
#include <observability/logs/Logger.hh>
#include <observability/logs/Scopes.hh>

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <string_view>

#include <esp_event.h>
#include <esp_netif.h>
#include <freertos/FreeRTOS.h>

namespace esp32::connectivity
{
    // Station-mode adapter for esp_wifi. Credentials stay in RAM; only SystemAO persists them.
    // The driver disconnects asynchronously, so replacing a network waits for the disconnect
    // event before the new connection starts, and that event is not reported to the listener.
    class WiFiStation final : public ::connectivity::wifi::interface::WiFi
    {
    public:
        using Error = ::connectivity::wifi::interface::WiFiError;

        explicit WiFiStation(::observability::logs::LogEmitter logEmitter = {}) noexcept
            : logger_(::observability::logs::scopes::WIFI_STATION, logEmitter)
        {
        }

        WiFiStation(WiFiStation const &) = delete;
        WiFiStation &operator=(WiFiStation const &) = delete;

        void setListener(::connectivity::wifi::interface::WiFiListener &listener) noexcept override;
        // The first call initializes the driver and may take a few hundred milliseconds.
        std::expected<void, Error> start() override;
        std::expected<void, Error> stop() override;
        std::expected<void, Error> connect(std::string_view ssid, std::string_view password) override;
        std::expected<void, Error> disconnect() override;

    private:
        enum class State : std::uint8_t
        {
            idle,
            connecting,
            connected,
            replacing, // Disconnect requested; connect to the pending network afterwards.
            leaving    // Disconnect requested; stay idle afterwards.
        };

        struct Credentials
        {
            std::array<std::uint8_t, 32U> ssid{};
            std::array<std::uint8_t, 64U> password{};
            bool open{true};
        };

        static void handleEvent(void *context, esp_event_base_t base, std::int32_t id, void *data);

        [[nodiscard]] esp_err_t initializeDriver() noexcept;
        [[nodiscard]] bool connectPending() noexcept;
        void onDriverDisconnected(std::uint8_t reason) noexcept;
        void onDriverGotIp() noexcept;
        void onDriverLostIp() noexcept;
        // After a network was not found: lists what the radio can see, with names on the console only.
        void startDiagnosticScan() noexcept;
        void onDriverScanDone(bool succeeded) noexcept;

        ::observability::logs::Logger logger_;
        ::connectivity::wifi::interface::WiFiListener *listener_{nullptr};
        esp_netif_t *netif_{nullptr};
        bool driverInitialized_{false};
        bool handlersRegistered_{false};
        bool started_{false};

        // Shared between the WiFiAO task and the system event task.
        portMUX_TYPE lock_ = portMUX_INITIALIZER_UNLOCKED;
        State state_{State::idle};
        Credentials pending_{};
        std::int64_t disconnectRequestedUs_{0};
        bool networkMissing_{false};
        bool scanning_{false};
    };
} // namespace esp32::connectivity
