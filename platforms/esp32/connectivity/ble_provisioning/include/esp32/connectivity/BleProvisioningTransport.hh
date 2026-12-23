#pragma once

#include <connectivity/provisioning/interface/ProvisioningTransport.hh>
#include <observability/logs/Logger.hh>
#include <observability/logs/Scopes.hh>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <string_view>

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

struct ble_gap_event;
struct ble_gatt_access_ctxt;

namespace esp32::connectivity
{
    // NimBLE peripheral for ADR-009: LE Secure Connections only, passkey shown on the device,
    // no bonding, one connection.
    //
    // Threads: ProvisioningAO calls the port and only records intent; a private worker task
    // performs the blocking stack start and stop; NimBLE callbacks run on the host task.
    // NimBLE is a process-wide singleton, so create at most one instance.
    class BleProvisioningTransport final : public ::connectivity::provisioning::interface::ProvisioningTransport
    {
    public:
        using Error = ::connectivity::provisioning::interface::ProvisioningTransportError;

        explicit BleProvisioningTransport(
            std::string_view deviceName, ::observability::logs::LogEmitter logEmitter = {}) noexcept;

        BleProvisioningTransport(BleProvisioningTransport const &) = delete;
        BleProvisioningTransport &operator=(BleProvisioningTransport const &) = delete;

        void setListener(
            ::connectivity::provisioning::interface::ProvisioningTransportListener &listener) noexcept override;
        [[nodiscard]] std::expected<void, Error> start(
            ::connectivity::provisioning::PairingPasskey passkey) noexcept override;
        void stop() noexcept override;
        void publishStatus(::connectivity::provisioning::ProvisioningStatus const &status) noexcept override;

    private:
        static constexpr std::uint16_t NO_CONNECTION = 0xFFFFU;
        static constexpr std::size_t WORKER_STACK_SIZE = 4096U;
        static constexpr std::size_t MAX_NAME_LENGTH = 29U; // Fits one scan response.

        static void workerEntry(void *context);
        static void hostEntry(void *);
        static void onHostSynced();
        static void onHostReset(int reason);
        static int onGapEvent(ble_gap_event *event, void *context);
        static int onAttributeAccess(
            std::uint16_t connection, std::uint16_t attribute, ble_gatt_access_ctxt *access, void *context);

        void runWorker() noexcept;
        void applySession() noexcept;
        void sendStatusNotification() noexcept;
        [[nodiscard]] bool startHost() noexcept;
        void stopHost() noexcept;
        [[nodiscard]] int registerAttributes() noexcept;
        void advertise() noexcept;
        void reportFailure() noexcept;

        int handleGapEvent(ble_gap_event const &event) noexcept;
        void handleConnected(std::uint16_t connection) noexcept;
        void handleDisconnected() noexcept;
        void handleEncryptionChange(std::uint16_t connection, int status) noexcept;
        int handleCommandWrite(ble_gatt_access_ctxt &access) noexcept;
        int handleStatusRead(ble_gatt_access_ctxt &access) noexcept;
        [[nodiscard]] ::connectivity::provisioning::EncodedStatus currentStatus() noexcept;

        static BleProvisioningTransport *instance_;

        ::observability::logs::Logger logger_;
        ::connectivity::provisioning::interface::ProvisioningTransportListener *listener_{nullptr};
        std::array<char, MAX_NAME_LENGTH + 1U> name_{};

        TaskHandle_t worker_{nullptr};
        StaticTask_t workerControl_{};
        std::array<StackType_t, WORKER_STACK_SIZE> workerStack_{};

        // Intent, written by ProvisioningAO.
        std::atomic<bool> sessionRequested_{false};
        std::atomic<std::uint32_t> passkey_{0U};
        portMUX_TYPE statusLock_ = portMUX_INITIALIZER_UNLOCKED;
        ::connectivity::provisioning::EncodedStatus status_{};

        // Stack state, shared by the worker and the NimBLE host task.
        bool hostRunning_{false}; // Worker only.
        std::uint16_t statusHandle_{0U};
        std::atomic<bool> synced_{false};
        std::atomic<std::uint16_t> connection_{NO_CONNECTION};
        std::atomic<bool> authenticated_{false};
        std::atomic<bool> passkeyUsed_{false};
        std::atomic<bool> evicting_{false}; // The device itself is dropping the peer.
    };
} // namespace esp32::connectivity
