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
        Q_STATE_DECL(error);
        Q_STATE_DECL(firstConfiguration);
        Q_STATE_DECL(operational);
        Q_STATE_DECL(screensaver);
        Q_STATE_DECL(menu);
        Q_STATE_DECL(sensors);
        Q_STATE_DECL(settings);
        Q_STATE_DECL(screensaverSettings);
        Q_STATE_DECL(languageSettings);
        Q_STATE_DECL(homeScreenSettings);
        Q_STATE_DECL(home);

        enum class View : std::uint8_t
        {
            menu,
            sensors,
            settings,
            screensaverSettings,
            languageSettings,
            homeScreenSettings,
            home
        };

        void renderScreen(human_machine_interface::interface::DisplayScreen screen, std::uint8_t selectedItem = 0U);
        void resetScreensaverTimer();
        human_machine_interface::interface::DisplayInput readOperationalInput();

        human_machine_interface::interface::Display &display_;
        configuration::interface::ConfigurationStore &configurationStore_;
        QP::QTimeEvt transitionTimer_;
        QP::QTimeEvt inputTimer_;
        QP::QTimeEvt screensaverTimer_;
        configuration::Language language_{configuration::Language::english};
        configuration::ScreensaverScreen screensaverScreen_{configuration::ScreensaverScreen::disabled};
        human_machine_interface::interface::DisplayScreen homeScreen_{
            human_machine_interface::interface::DisplayScreen::TANK_LEVEL};
        View activeView_{View::menu};
        View screensaverReturnView_{View::menu};
        std::uint8_t mainMenuSelection_{0U};
        std::uint8_t settingsSelection_{0U};
        std::uint8_t screensaverSelection_{0U};
        std::uint8_t languageSelection_{0U};
        std::uint8_t homeScreenSelection_{2U};
    };

} // namespace runtime::actors