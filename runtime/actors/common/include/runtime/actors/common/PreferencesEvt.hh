#pragma once

#include <configuration/configuration/Configuration.hh>

#include <qpcpp.hpp>

namespace runtime::actors
{
    // Proposed with CONFIG_CHANGED_SIG, confirmed by SystemAO with CONFIG_LOADED_SIG.
    struct PreferencesEvt final : QP::QEvt
    {
        configuration::UserPreferences preferences{};
    };
} // namespace runtime::actors
