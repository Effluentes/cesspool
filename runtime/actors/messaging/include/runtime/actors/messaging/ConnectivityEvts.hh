#pragma once

#include <cloud/device_api/Messages.hh>
#include <configuration/settings/Configuration.hh>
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
        configuration::settings::WifiConfiguration credentials{};
        WifiConnectMode mode{WifiConnectMode::persistent};
        std::uint8_t token{0U};
    };

    // Proven by a real connection and ready to be stored as one unit.
    struct ProvisionedNetworkEvt final : QP::QEvt
    {
        configuration::settings::WifiConfiguration credentials{};
        configuration::settings::ServerUrl serverUrl{};
    };

    struct ServerSelectedEvt final : QP::QEvt
    {
        configuration::settings::ServerUrl url{};
        device::identity::DeviceCredential credential{};
    };

    struct WifiLinkLostEvt final : QP::QEvt
    {
        connectivity::wifi::interface::WiFiDisconnectReason reason{
            connectivity::wifi::interface::WiFiDisconnectReason::unspecified};
    };

    struct WifiVerificationEvt final : QP::QEvt
    {
        connectivity::wifi::interface::WiFiDisconnectReason reason{
            connectivity::wifi::interface::WiFiDisconnectReason::unspecified};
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
        foundation::core::FixedString<connectivity::provisioning::PairingPasskey::DIGITS> passkey{};
    };

    struct CloudResponseEvt final : QP::QEvt
    {
        cloud::device_api::ConfigurationResponse response{};
    };

    struct DeviceClaimEvt final : QP::QEvt
    {
        cloud::device_api::ClaimCode code{};
    };
} // namespace runtime::actors
