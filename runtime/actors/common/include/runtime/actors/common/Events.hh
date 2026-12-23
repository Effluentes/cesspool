#pragma once

#include <cstdint>
#include <type_traits>
#include <qpcpp.hpp>
#include <runtime/actors/common/ConfigurationSettingsEvt.hh>

namespace runtime::actors
{
    enum class FaultSeverity : std::uint8_t
    {
        Warning,
        Critical
    };

    enum class FaultCode : std::uint32_t
    {
        Unknown = 0U,
        ProvisioningInvalidConfiguration = 0x1001U,
        ProvisioningAborted = 0x1002U,
        ConfigurationStorageFailure = 0x1003U
    };

    struct FaultRaisedEvt final : public QP::QEvt
    {
        FaultCode faultCode{FaultCode::Unknown};
        FaultSeverity severity{FaultSeverity::Warning};
        bool recoverable{false};
    };

    // Union determining the maximum block size for the QP medium event pool (QF::poolInit).
    // Every member must be trivially destructible (POD-compatible for QP pool recycling).
    union LargestEvt
    {
        QP::QEvt base;
        FaultRaisedEvt faultRaised;
        ConfigurationSettingsEvt configurationSettings;

        LargestEvt() noexcept {}
        ~LargestEvt() noexcept = default;
    };

    static_assert(
        std::is_trivially_destructible_v<FaultRaisedEvt>,
        "FaultRaisedEvt must be trivially destructible for QP event pool");
    static_assert(
        std::is_trivially_destructible_v<ConfigurationSettingsEvt>,
        "ConfigurationSettingsEvt must be trivially destructible for QP event pool");
    static_assert(
        std::is_trivially_destructible_v<LargestEvt>,
        "LargestEvt must be trivially destructible for QP event pool");
} // namespace runtime::actors
