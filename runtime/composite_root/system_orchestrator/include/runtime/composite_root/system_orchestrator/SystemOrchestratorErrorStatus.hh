#pragma once

namespace runtime::composite_root
{
    enum class SystemOrchestratorErrorStatus
    {
        UnknownError,
        ProvisioningStartFailed,
        DisplayStartFailed,
        SystemStartFailed,
        ConfigRequestPostFailed
    };
}