#pragma once

#include <configuration/configuration/Configuration.hh>
#include <qpcpp.hpp>

namespace runtime::actors
{
    struct ConfigurationSettingsEvt final : QP::QEvt
    {
        configuration::Language language{configuration::Language::english};
        configuration::ScreensaverScreen screensaverScreen{
            configuration::ScreensaverScreen::disabled};
        configuration::HomeScreen homeScreen{configuration::HomeScreen::tank_level};
    };
} // namespace runtime::actors
