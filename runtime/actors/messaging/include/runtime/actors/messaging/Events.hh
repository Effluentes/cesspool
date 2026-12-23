#pragma once

#include <monitoring/level/Level.hh>
#include <runtime/actors/messaging/ConnectivityEvts.hh>
#include <runtime/actors/messaging/InputEvt.hh>
#include <runtime/actors/messaging/PreferencesEvt.hh>

#include <cstdint>
#include <type_traits>

#include <qpcpp.hpp>

namespace runtime::actors
{
    enum class FaultSeverity : std::uint8_t
    {
        warning,
        critical
    };

    enum class FaultCode : std::uint32_t
    {
        unknown = 0U,
        provisioningInvalidConfiguration = 0x1001U,
        provisioningAborted = 0x1002U,
        configurationStorageFailure = 0x1003U
    };

    struct FaultRaisedEvt final : public QP::QEvt
    {
        FaultCode faultCode{FaultCode::unknown};
        FaultSeverity severity{FaultSeverity::warning};
        bool recoverable{false};
    };

    struct LevelReadingEvt final : public QP::QEvt
    {
        monitoring::level::Reading reading{};
        std::chrono::microseconds received{};
    };
    static_assert(std::is_trivially_destructible_v<LevelReadingEvt>);

    // Union determining the maximum block size for the QP medium event pool (QF::poolInit).
    // Every member must be trivially destructible (POD-compatible for QP pool recycling).
    union LargestEvt
    {
        QP::QEvt base;
        FaultRaisedEvt faultRaised;
        PreferencesEvt preferences;
        WifiConnectEvt wifiConnect;
        ProvisionedNetworkEvt provisionedNetwork;
        ServerSelectedEvt serverSelected;
        WifiLinkLostEvt wifiLinkLost;
        WifiVerificationEvt wifiVerification;
        ProvisioningCommandEvt provisioningCommand;
        ProvisioningRejectedEvt provisioningRejected;
        ProvisioningViewEvt provisioningView;
        CloudResponseEvt cloudResponse;
        DeviceClaimEvt deviceClaim;
        InputEvt input;
        LevelReadingEvt levelReading;

        LargestEvt() noexcept {}
        ~LargestEvt() noexcept = default;
    };

    static_assert(
        std::is_trivially_destructible_v<FaultRaisedEvt>,
        "FaultRaisedEvt must be trivially destructible for QP event pool");
    static_assert(
        std::is_trivially_destructible_v<InputEvt>, "InputEvt must be trivially destructible for QP event pool");
    static_assert(
        std::is_trivially_destructible_v<PreferencesEvt>,
        "PreferencesEvt must be trivially destructible for QP event pool");
    static_assert(
        std::is_trivially_destructible_v<WifiConnectEvt> &&
            std::is_trivially_destructible_v<ProvisionedNetworkEvt> &&
            std::is_trivially_destructible_v<ServerSelectedEvt> &&
            std::is_trivially_destructible_v<WifiLinkLostEvt> &&
            std::is_trivially_destructible_v<WifiVerificationEvt> &&
            std::is_trivially_destructible_v<ProvisioningCommandEvt> &&
            std::is_trivially_destructible_v<ProvisioningRejectedEvt> &&
            std::is_trivially_destructible_v<ProvisioningViewEvt> &&
            std::is_trivially_destructible_v<CloudResponseEvt> &&
            std::is_trivially_destructible_v<DeviceClaimEvt>,
        "Connectivity events must be trivially destructible for QP event pool");
    static_assert(
        std::is_trivially_destructible_v<LargestEvt>,
        "LargestEvt must be trivially destructible for QP event pool");
} // namespace runtime::actors
