#pragma once

#include <cloud/configuration_sync/Messages.hh>
#include <configuration/configuration/Configuration.hh>
#include <connectivity/provisioning/PairingPasskey.hh>
#include <connectivity/provisioning/ProvisioningProtocol.hh>
#include <connectivity/wifi/interface/WiFi.hh>

#include <cstdint>
#include <qpcpp.hpp>

namespace runtime::actors
{
    // Q_NEW does not run constructors: every initializer must assign every field.

    enum class WifiConnectMode : std::uint8_t
    {
        persistent,  // Known-good credentials: reconnect forever with backoff.
        verification // Candidate credentials: report the result, then stop on failure.
    };

    struct WifiConnectEvt final : QP::QEvt
    {
        configuration::WifiConfiguration credentials{};
        WifiConnectMode mode{WifiConnectMode::persistent};
        std::uint8_t token{0U};
    };

    // Proven by a real connection and ready to be stored as one unit.
    struct ProvisionedNetworkEvt final : QP::QEvt
    {
        configuration::WifiConfiguration credentials{};
        configuration::ServerUrl serverUrl{};
    };

    struct ServerSelectedEvt final : QP::QEvt
    {
        configuration::ServerUrl url{};
        configuration::DeviceCredential credential{};
    };

    struct WifiLinkLostEvt final : QP::QEvt
    {
        connectivity::interface::WiFiDisconnectReason reason{
            connectivity::interface::WiFiDisconnectReason::UNSPECIFIED};
    };

    struct WifiVerificationEvt final : QP::QEvt
    {
        connectivity::interface::WiFiDisconnectReason reason{
            connectivity::interface::WiFiDisconnectReason::UNSPECIFIED};
        std::uint8_t token{0U};
        bool succeeded{false};
    };

    struct ProvisioningCommandEvt final : QP::QEvt
    {
        connectivity::provisioning::ProvisionCommand command{};
    };

    struct ProvisioningRejectedEvt final : QP::QEvt
    {
        connectivity::provisioning::ProvisioningError error{
            connectivity::provisioning::ProvisioningError::none};
    };

    struct ProvisioningViewEvt final : QP::QEvt
    {
        connectivity::provisioning::ProvisioningPhase phase{
            connectivity::provisioning::ProvisioningPhase::unavailable};
        connectivity::provisioning::ProvisioningError error{
            connectivity::provisioning::ProvisioningError::none};
        configuration::FixedString<connectivity::provisioning::PairingPasskey::DIGITS> passkey{};
    };

    struct CloudResponseEvt final : QP::QEvt
    {
        cloud::ConfigurationResponse response{};
    };

    struct DeviceClaimEvt final : QP::QEvt
    {
        cloud::ClaimCode code{};
    };
} // namespace runtime::actors
