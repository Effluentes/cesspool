#pragma once

#include <runtime/application/system_orchestrator/SystemOrchestrator.hh>

namespace master
{
    // Registers every actor with the task watchdog. The returned callbacks report their progress.
    [[nodiscard]] runtime::application::SystemOrchestrator::ProgressCallbacks startActorWatchdog() noexcept;
} // namespace master
