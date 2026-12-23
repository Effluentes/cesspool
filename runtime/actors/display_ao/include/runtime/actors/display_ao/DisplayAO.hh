#pragma once

#include <human_machine_interface/display/interface/Display.hh>
#include <human_machine_interface/input/interface/InputDevice.hh>
#include <observability/logs/Logger.hh>
#include <observability/logs/Scopes.hh>
#include <runtime/actors/messaging/Events.hh>
#include <runtime/actors/messaging/ProgressSignal.hh>
#include <runtime/actors/messaging/Signals.hh>

#include <cstdint>
#include <optional>

#include <qpcpp.hpp>

namespace runtime::actors
{
    // Navigation between screens. What the screens say is decided by
    // human_machine_interface::presentation.
    class DisplayAO final : public QP::QActive, public human_machine_interface::input::interface::InputListener
    {
    public:
        DisplayAO(
            human_machine_interface::display::interface::Display &display,
            human_machine_interface::input::interface::InputDevice &input,
            observability::logs::LogEmitter logEmitter = {}) noexcept;

        DisplayAO(DisplayAO const &) = delete;
        DisplayAO &operator=(DisplayAO const &) = delete;
        DisplayAO(DisplayAO &&) = delete;
        DisplayAO &operator=(DisplayAO &&) = delete;

        // Runs on a task of the input adapter.
        void onInput(human_machine_interface::input::interface::InputEvent input) noexcept override;

        void startProgress(ProgressSignal::Callback callback) noexcept { progress_.start(callback); }

    private:
        Q_STATE_DECL(initial);
        Q_STATE_DECL(supervised);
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

        void renderScreen(
            human_machine_interface::display::interface::DisplayScreen screen, std::uint8_t selectedItem = 0U);
        void renderActiveView();
        void openView(View view);
        void renderProvisioningStatus(ProvisioningViewEvt const &status);
        void renderDeviceClaim();
        void publishPreferences();
        void resetScreensaverTimer();

        // Every input inside `interactive` postpones the screensaver.
        [[nodiscard]] human_machine_interface::input::interface::InputEvent acceptInput(QP::QEvt const &event);
        // Redraws the active view when the input moved the selection.
        void moveSelection(
            std::uint8_t &selection,
            human_machine_interface::display::interface::DisplayScreen screen,
            human_machine_interface::input::interface::InputEvent input);
        // Keys that mean the same on every settings page; empty for `select`, which the page handles.
        [[nodiscard]] std::optional<QP::QState> navigateSettingsPage(
            std::uint8_t &selection,
            human_machine_interface::display::interface::DisplayScreen screen,
            human_machine_interface::input::interface::InputEvent input);
        QP::QState transitionToHomeScreen();
        QP::QState returnToScreensaverView();

        human_machine_interface::display::interface::Display &display_;
        human_machine_interface::input::interface::InputDevice &input_;
        observability::logs::Logger logger_;
        QP::QTimeEvt transitionTimer_;
        QP::QTimeEvt screensaverTimer_;
        ProgressSignal progress_{*this};
        configuration::settings::UserPreferences preferences_{};
        View activeView_{View::menu};
        View screensaverReturnView_{View::menu};
        std::uint8_t mainMenuSelection_{0U};
        std::uint8_t settingsSelection_{0U};
        std::uint8_t screensaverSelection_{0U};
        std::uint8_t languageSelection_{0U};
        std::uint8_t homeScreenSelection_{0U};
        cloud::device_api::ClaimCode claimCode_{};
        bool claimDismissed_{false};
    };

} // namespace runtime::actors
