#pragma once

#include <connectivity/provisioning/interface/ProvisioningTransport.hh>
#include <observability/logs/Logger.hh>
#include <observability/logs/Scopes.hh>

#include <atomic>
#include <cstdint>
#include <expected>

#include <esp_timer.h>

namespace esp32::connectivity
{
    // Stands in for Bluetooth in the Wokwi simulator, which does not emulate the radio (ADR-013).
    // Plays a phone that connects and sends the Wokwi-GUEST network. It performs no pairing, so
    // it must never run on a real device.
    //
    // Threads: ProvisioningAO calls the port; the phone acts on the esp_timer task.
    class SimulatedProvisioningTransport final : public ::connectivity::provisioning::interface::ProvisioningTransport
    {
    public:
        using Error = ::connectivity::provisioning::interface::ProvisioningTransportError;

        explicit SimulatedProvisioningTransport(::observability::logs::LogEmitter logEmitter = {}) noexcept;

        SimulatedProvisioningTransport(SimulatedProvisioningTransport const &) = delete;
        SimulatedProvisioningTransport &operator=(SimulatedProvisioningTransport const &) = delete;

        void setListener(
            ::connectivity::provisioning::interface::ProvisioningTransportListener &listener) noexcept override;
        [[nodiscard]] std::expected<void, Error> start(
            ::connectivity::provisioning::PairingPasskey passkey) noexcept override;
        void stop() noexcept override;
        void publishStatus(::connectivity::provisioning::ProvisioningStatus const &status) noexcept override;

    private:
        enum class PhoneAction : std::uint8_t
        {
            none,
            connect,
            sendCommand
        };

        static void onTimer(void *context);

        void schedule(PhoneAction action, std::uint64_t delayUs) noexcept;
        void sendCommand() noexcept;

        ::observability::logs::Logger logger_;
        ::connectivity::provisioning::interface::ProvisioningTransportListener *listener_{nullptr};
        esp_timer_handle_t timer_{nullptr};
        std::atomic<PhoneAction> nextAction_{PhoneAction::none};
        std::uint8_t requestId_{0U}; // Timer task only.
    };
} // namespace esp32::connectivity
