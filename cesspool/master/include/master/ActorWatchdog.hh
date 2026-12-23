#pragma once

#include <runtime/composite_root/system_orchestrator/SystemOrchestrator.hh>

namespace master
{
    // Registers every actor with the task watchdog. The returned callbacks report their progress.
    [[nodiscard]] runtime::composite_root::SystemOrchestrator::ProgressCallbacks startActorWatchdog() noexcept;
} // namespace master
