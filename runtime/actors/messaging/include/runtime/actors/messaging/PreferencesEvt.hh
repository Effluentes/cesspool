#pragma once

#include <configuration/settings/Configuration.hh>

#include <qpcpp.hpp>

namespace runtime::actors
{
    // Proposed with CONFIG_CHANGED_SIG, confirmed by SystemAO with CONFIG_LOADED_SIG.
    struct PreferencesEvt final : QP::QEvt
    {
        configuration::settings::UserPreferences preferences{};
    };
} // namespace runtime::actors
