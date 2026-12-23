#pragma once

#include <connectivity/provisioning/PairingPasskey.hh>
#include <connectivity/provisioning/ProvisioningProtocol.hh>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>

namespace connectivity::provisioning::interface
{
    enum class ProvisioningTransportError : std::uint8_t
    {
        notSupported,
        operationFailed
    };

    // Callbacks may arrive on any task; implementations must not block.
    class ProvisioningTransportListener
    {
    public:
        virtual ~ProvisioningTransportListener() = default;

        // Reported only once the link is encrypted and authenticated with the passkey.
        virtual void onPeerConnected() noexcept = 0;
        virtual void onPeerDisconnected() noexcept = 0;
        virtual void onPairingFailed() noexcept = 0;
        virtual void onCommand(std::span<std::byte const> frame) noexcept = 0;
        // The started session cannot continue; the receiver decides when to start again.
        virtual void onTransportFailed() noexcept = 0;
    };

    // Contract for every platform adapter:
    // - LE Secure Connections with MITM protection; unauthenticated writes are rejected.
    // - Advertising resumes automatically after the peer disconnects.
    // - No call may block; stop() is idempotent. Slow bring-up runs in the background and
    //   reports a late failure through onTransportFailed().
    // - stop() immediately followed by start() replaces the passkey and drops the peer.
    class ProvisioningTransport
    {
    public:
        virtual ~ProvisioningTransport() = default;

        virtual void setListener(ProvisioningTransportListener &listener) noexcept = 0;
        [[nodiscard]] virtual std::expected<void, ProvisioningTransportError> start(
            provisioning::PairingPasskey passkey) noexcept = 0;
        virtual void stop() noexcept = 0;
        virtual void publishStatus(provisioning::ProvisioningStatus const &status) noexcept = 0;
    };
} // namespace connectivity::provisioning::interface
