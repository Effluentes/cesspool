#pragma once

#include <cstdint>
#include <qpcpp.hpp>
#include <observability/logs/Logger.hh>
#include <observability/logs/Scopes.hh>
#include <runtime/actors/common/Signals.hh>
#include <runtime/actors/common/ConfigurationSettingsEvt.hh>
#include <runtime/actors/common/ConnectivityEvts.hh>
#include <human_machine_interface/display/interface/Display.hh>

namespace runtime::actors
{
    class DisplayAO final : public QP::QActive
    {
    public:
        explicit DisplayAO(
            human_machine_interface::interface::Display &display,
            observability::logs::LogEmitter logEmitter = {}) noexcept;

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
        Q_STATE_DECL(deviceClaim);
        Q_STATE_DECL(interactive);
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
        void renderActiveView();
        void renderProvisioningStatus(ProvisioningViewEvt const &status);
        void renderDeviceClaim();
        void applyConfiguration(ConfigurationSettingsEvt const &settings) noexcept;
        void publishConfigurationUpdate();
        void publishSystemResetRequest();
        void publishFactoryResetRequest();
        void resetScreensaverTimer();
        QP::QState transitionToHomeScreen();
        QP::QState returnToScreensaverView();
        human_machine_interface::interface::DisplayInput readOperationalInput();

        human_machine_interface::interface::Display &display_;
        observability::logs::Logger logger_;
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
        cloud::ClaimCode claimCode_{};
        bool claimDismissed_{false};
    };

} // namespace runtime::actors
