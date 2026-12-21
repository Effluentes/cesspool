#pragma once

#include <cstdint>
#include <qpcpp.hpp>
#include <runtime/actors/common/Signals.hh>
#include <configuration/configuration/interface/ConfigurationStore.hh>
#include <human_machine_interface/display/interface/Display.hh>

namespace runtime::actors
{
    class DisplayAO final : public QP::QActive
    {
    public:
        DisplayAO(
            human_machine_interface::interface::Display &display,
            configuration::interface::ConfigurationStore &configurationStore) noexcept;

        DisplayAO(DisplayAO const &) = delete;
        DisplayAO &operator=(DisplayAO const &) = delete;
        DisplayAO(DisplayAO &&) = delete;
        DisplayAO &operator=(DisplayAO &&) = delete;

    private:
        Q_STATE_DECL(initial);
        Q_STATE_DECL(splash);
        Q_STATE_DECL(postSplash);
        Q_STATE_DECL(firstConfiguration);
        Q_STATE_DECL(menu);
        Q_STATE_DECL(sensors);
        Q_STATE_DECL(settings);
        Q_STATE_DECL(languageSettings);
        Q_STATE_DECL(homeScreenSettings);
        Q_STATE_DECL(home);

        void renderScreen(human_machine_interface::interface::DisplayScreen screen, std::uint8_t selectedItem = 0U);

        human_machine_interface::interface::Display &display_;
        configuration::interface::ConfigurationStore &configurationStore_;
        QP::QTimeEvt transitionTimer_;
        QP::QTimeEvt inputTimer_;
        configuration::Language language_{configuration::Language::english};
        human_machine_interface::interface::DisplayScreen homeScreen_{
            human_machine_interface::interface::DisplayScreen::TANK_LEVEL};
        std::uint8_t mainMenuSelection_{0U};
        std::uint8_t settingsSelection_{0U};
        std::uint8_t languageSelection_{0U};
        std::uint8_t homeScreenSelection_{2U};
    };

} // namespace runtime::actors