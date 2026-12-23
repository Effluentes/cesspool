#include <runtime/actors/display_ao/DisplayAO.hh>

#include <human_machine_interface/presentation/Menu.hh>
#include <human_machine_interface/presentation/ScreenContent.hh>
#include <runtime/actors/common/EventBus.hh>
#include <runtime/actors/common/TimeTicks.hh>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <utility>

namespace runtime::actors
{
    namespace
    {
        using namespace std::chrono_literals;
        namespace presentation = human_machine_interface::presentation;
        using human_machine_interface::interface::DisplayScreen;
        using human_machine_interface::interface::InputEvent;

        constexpr QP::QTimeEvtCtr TRANSITION_SCREEN_TICKS = toQpTicks(3s);
        constexpr QP::QTimeEvtCtr SCREENSAVER_TIMEOUT_TICKS = toQpTicks(1min);
        // Queue slots kept free for other actors when the knob is turned faster than the display
        // can be redrawn; surplus steps are dropped.
        constexpr std::uint_fast16_t INPUT_EVENT_MARGIN = 4U + PROGRESS_MARGIN;

        // DisplayContent carries C strings, while FixedString is not null-terminated at capacity.
        template <std::size_t Capacity>
        std::array<char, Capacity + 1U> toCString(foundation::FixedString<Capacity> const &text) noexcept
        {
            std::array<char, Capacity + 1U> buffer{};
            std::ranges::copy(text.view(), buffer.begin());
            return buffer;
        }

        // Index of a stored setting in its menu; the first entry for an unknown value.
        template <typename Setting>
        std::uint8_t menuIndex(Setting value) noexcept
        {
            return configuration::isValid(value) ? std::to_underlying(value) : std::uint8_t{0U};
        }
    } // namespace

    DisplayAO::DisplayAO(
        human_machine_interface::interface::Display &display,
        human_machine_interface::interface::InputDevice &input,
        observability::logs::LogEmitter logEmitter) noexcept
        : QP::QActive(Q_STATE_CAST(&DisplayAO::initial)),
          display_(display),
          input_(input),
          logger_(observability::logs::scopes::DISPLAY_AO, logEmitter),
          transitionTimer_(this, std::to_underlying(Signals::TRANSITION_TIMEOUT_SIG), 0U),
          screensaverTimer_(this, std::to_underlying(Signals::SCREENSAVER_TIMEOUT_SIG), 0U)
    {
    }

    void DisplayAO::onInput(InputEvent input) noexcept
    {
        (void)bus::tryPost<Signals::DISPLAY_INPUT_SIG>(
            *this, nullptr, INPUT_EVENT_MARGIN, [input](InputEvt &evt) noexcept { evt.input = input; });
    }

    void DisplayAO::renderScreen(DisplayScreen screen, std::uint8_t selectedItem)
    {
        display_.showScreen(
            screen, presentation::localizeScreen(screen, preferences_.language), selectedItem);
    }

    void DisplayAO::renderProvisioningStatus(ProvisioningViewEvt const &status)
    {
        const auto passkey = toCString(status.passkey);
        display_.showScreen(
            DisplayScreen::firstConfiguration,
            presentation::provisioningContent(
                status.phase, status.error, passkey.data(), preferences_.language));
    }

    void DisplayAO::renderDeviceClaim()
    {
        const auto code = toCString(claimCode_);
        display_.showScreen(
            DisplayScreen::deviceClaim, presentation::deviceClaimContent(code.data(), preferences_.language));
    }

    void DisplayAO::renderActiveView()
    {
        switch (activeView_)
        {
        case View::menu:
            renderScreen(DisplayScreen::mainMenu, mainMenuSelection_);
            break;
        case View::sensors:
            renderScreen(DisplayScreen::sensors);
            break;
        case View::settings:
            renderScreen(DisplayScreen::settings, settingsSelection_);
            break;
        case View::screensaverSettings:
            renderScreen(DisplayScreen::screensaverSettings, screensaverSelection_);
            break;
        case View::languageSettings:
            renderScreen(DisplayScreen::languageSettings, languageSelection_);
            break;
        case View::homeScreenSettings:
            renderScreen(DisplayScreen::homeScreenSettings, homeScreenSelection_);
            break;
        case View::home:
            renderScreen(presentation::toDisplayScreen(preferences_.homeScreen));
            break;
        default:
            break;
        }
    }

    void DisplayAO::openView(View view)
    {
        activeView_ = view;
        renderActiveView();
    }

    void DisplayAO::publishPreferences()
    {
        bus::publish<Signals::CONFIG_CHANGED_SIG>(
            this, [this](PreferencesEvt &evt) noexcept { evt.preferences = preferences_; });
    }

    void DisplayAO::resetScreensaverTimer()
    {
        if (presentation::screensaverTarget(preferences_.screensaverScreen).has_value())
        {
            screensaverTimer_.rearm(SCREENSAVER_TIMEOUT_TICKS);
        }
        else
        {
            screensaverTimer_.disarm();
        }
    }

    InputEvent DisplayAO::acceptInput(QP::QEvt const &event)
    {
        resetScreensaverTimer();
        return static_cast<InputEvt const &>(event).input;
    }

    void DisplayAO::moveSelection(std::uint8_t &selection, DisplayScreen screen, InputEvent input)
    {
        if (input != InputEvent::next && input != InputEvent::previous)
        {
            return;
        }
        selection = presentation::moveSelection(
            selection,
            presentation::menuItemCount(screen),
            input == InputEvent::next ? presentation::Direction::next : presentation::Direction::previous);
        renderActiveView();
    }

    std::optional<QP::QState> DisplayAO::navigateSettingsPage(
        std::uint8_t &selection, DisplayScreen screen, InputEvent input)
    {
        switch (input)
        {
        case InputEvent::select:
            return std::nullopt;
        case InputEvent::back:
            return tran(&DisplayAO::settings);
        case InputEvent::home:
            return transitionToHomeScreen();
        case InputEvent::next:
        case InputEvent::previous:
        default:
            moveSelection(selection, screen, input);
            return QP::QState{Q_HANDLED()};
        }
    }

    QP::QState DisplayAO::transitionToHomeScreen()
    {
        if (preferences_.homeScreen == configuration::HomeScreen::mainMenu)
        {
            return tran(&DisplayAO::menu);
        }
        return tran(&DisplayAO::home);
    }

    QP::QState DisplayAO::returnToScreensaverView()
    {
        switch (screensaverReturnView_)
        {
        case View::menu:
            return tran(&DisplayAO::menu);
        case View::sensors:
            return tran(&DisplayAO::sensors);
        case View::settings:
            return tran(&DisplayAO::settings);
        case View::screensaverSettings:
            return tran(&DisplayAO::screensaverSettings);
        case View::languageSettings:
            return tran(&DisplayAO::languageSettings);
        case View::homeScreenSettings:
            return tran(&DisplayAO::homeScreenSettings);
        case View::home:
            return transitionToHomeScreen(); // The home screen may have changed meanwhile.
        default:
            return tran(&DisplayAO::menu);
        }
    }

    Q_STATE_DEF(DisplayAO, initial)
    {
        (void)e;
        bus::subscribe<Signals::CONFIG_LOADED_SIG>(*this);
        bus::subscribe<Signals::DISPLAY_SHOW_FIRST_CONFIGURATION_SIG>(*this);
        bus::subscribe<Signals::DISPLAY_SHOW_ERROR_SIG>(*this);
        bus::subscribe<Signals::DISPLAY_PROVISIONING_STATUS_SIG>(*this);
        bus::subscribe<Signals::DISPLAY_DEVICE_CLAIM_SIG>(*this);
        bus::subscribe<Signals::DISPLAY_DEVICE_CLAIMED_SIG>(*this);
        input_.setListener(*this);
        logger_.info("Initializing DisplayAO");
        return tran(&DisplayAO::splash);
    }

    Q_STATE_DEF(DisplayAO, supervised)
    {
        if (e->sig == Signals::ACTOR_PROGRESS_SIG)
        {
            progress_.dispatch(e);
            return Q_HANDLED();
        }
        return super(&QP::QHsm::top);
    }

    Q_STATE_DEF(DisplayAO, splash)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            logger_.info("State: SPLASH");
            return Q_HANDLED();
        }

        case Q_INIT_SIG:
        {
            logger_.debug("State: SPLASH - INIT");
            renderScreen(DisplayScreen::splash);
            return Q_HANDLED();
        }

        case Signals::CONFIG_LOADED_SIG:
        {
            logger_.info("CONFIG_LOADED_SIG -> POST_SPLASH");
            preferences_ = Q_EVT_CAST(PreferencesEvt)->preferences;
            return tran(&DisplayAO::postSplash);
        }

        case Signals::DISPLAY_SHOW_ERROR_SIG:
        {
            return tran(&DisplayAO::error);
        }

        case Signals::DISPLAY_SHOW_FIRST_CONFIGURATION_SIG:
        {
            logger_.info("DISPLAY_SHOW_FIRST_CONFIGURATION_SIG");
            return tran(&DisplayAO::firstConfiguration);
        }

        default:
        {
            return super(&DisplayAO::supervised);
        }
        }
    }

    Q_STATE_DEF(DisplayAO, postSplash)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            logger_.info("State: POST_SPLASH (3s)");
            renderScreen(DisplayScreen::postSplash);
            transitionTimer_.armX(TRANSITION_SCREEN_TICKS, 0U);
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            transitionTimer_.disarm();
            return Q_HANDLED();
        }

        case Signals::TRANSITION_TIMEOUT_SIG:
        {
            logger_.info("POST_SPLASH finished -> OPERATIONAL");
            return tran(&DisplayAO::operational);
        }

        case Signals::CONFIG_LOADED_SIG:
        {
            preferences_ = Q_EVT_CAST(PreferencesEvt)->preferences;
            renderScreen(DisplayScreen::postSplash);
            return Q_HANDLED();
        }

        case Signals::DISPLAY_SHOW_FIRST_CONFIGURATION_SIG:
        {
            logger_.info("DISPLAY_SHOW_FIRST_CONFIGURATION_SIG");
            return tran(&DisplayAO::firstConfiguration);
        }

        case Signals::DISPLAY_SHOW_ERROR_SIG:
        {
            return tran(&DisplayAO::error);
        }

        default:
        {
            return super(&DisplayAO::supervised);
        }
        }
    }

    Q_STATE_DEF(DisplayAO, operational)
    {
        switch (e->sig)
        {
        case Q_INIT_SIG:
        {
            return tran(&DisplayAO::interactive);
        }

        case Signals::DISPLAY_SHOW_FIRST_CONFIGURATION_SIG:
        {
            return tran(&DisplayAO::firstConfiguration);
        }

        case Signals::DISPLAY_SHOW_ERROR_SIG:
        {
            return tran(&DisplayAO::error);
        }

        case Signals::DISPLAY_DEVICE_CLAIM_SIG:
        {
            auto const &code = Q_EVT_CAST(DeviceClaimEvt)->code;
            if (claimDismissed_ && code == claimCode_)
            {
                return Q_HANDLED();
            }
            claimCode_ = code;
            claimDismissed_ = false;
            return tran(&DisplayAO::deviceClaim);
        }

        default:
        {
            return super(&DisplayAO::supervised);
        }
        }
    }

    Q_STATE_DEF(DisplayAO, deviceClaim)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            logger_.info("State: DEVICE_CLAIM");
            renderDeviceClaim();
            return Q_HANDLED();
        }

        case Signals::DISPLAY_DEVICE_CLAIM_SIG:
        {
            // Repeated on every server poll: redraw only when the code changes.
            auto const &code = Q_EVT_CAST(DeviceClaimEvt)->code;
            if (code != claimCode_)
            {
                claimCode_ = code;
                renderDeviceClaim();
            }
            return Q_HANDLED();
        }

        case Signals::DISPLAY_DEVICE_CLAIMED_SIG:
        {
            return tran(&DisplayAO::interactive);
        }

        case Signals::CONFIG_LOADED_SIG:
        {
            preferences_ = Q_EVT_CAST(PreferencesEvt)->preferences;
            renderDeviceClaim();
            return Q_HANDLED();
        }

        case Signals::DISPLAY_INPUT_SIG:
        {
            const auto input = Q_EVT_CAST(InputEvt)->input;
            if (input == InputEvent::next || input == InputEvent::previous)
            {
                return Q_HANDLED(); // Turning the knob by accident must not hide the code.
            }
            claimDismissed_ = true;
            return tran(&DisplayAO::interactive);
        }

        default:
        {
            return super(&DisplayAO::operational);
        }
        }
    }

    Q_STATE_DEF(DisplayAO, interactive)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            resetScreensaverTimer();
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            screensaverTimer_.disarm();
            return Q_HANDLED();
        }

        case Q_INIT_SIG:
        {
            return transitionToHomeScreen();
        }

        case Signals::SCREENSAVER_TIMEOUT_SIG:
        {
            if (!presentation::screensaverTarget(preferences_.screensaverScreen).has_value())
            {
                return Q_HANDLED();
            }
            screensaverReturnView_ = activeView_;
            return tran(&DisplayAO::screensaver);
        }

        case Signals::CONFIG_LOADED_SIG:
        {
            preferences_ = Q_EVT_CAST(PreferencesEvt)->preferences;
            resetScreensaverTimer();
            renderActiveView();
            return Q_HANDLED();
        }

        default:
        {
            return super(&DisplayAO::operational);
        }
        }
    }

    Q_STATE_DEF(DisplayAO, screensaver)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            const auto target = presentation::screensaverTarget(preferences_.screensaverScreen);
            if (target.has_value())
            {
                renderScreen(target.value());
            }
            return Q_HANDLED();
        }

        case Signals::CONFIG_LOADED_SIG:
        {
            preferences_ = Q_EVT_CAST(PreferencesEvt)->preferences;
            const auto target = presentation::screensaverTarget(preferences_.screensaverScreen);
            if (!target.has_value())
            {
                return returnToScreensaverView();
            }
            renderScreen(target.value());
            return Q_HANDLED();
        }

        case Signals::DISPLAY_INPUT_SIG:
        {
            return returnToScreensaverView(); // The first input only wakes the display.
        }

        default:
        {
            return super(&DisplayAO::operational);
        }
        }
    }

    Q_STATE_DEF(DisplayAO, firstConfiguration)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            logger_.info("State: FIRST_CONFIGURATION");
            renderScreen(DisplayScreen::firstConfiguration);
            return Q_HANDLED();
        }

        case Signals::DISPLAY_PROVISIONING_STATUS_SIG:
        {
            renderProvisioningStatus(*Q_EVT_CAST(ProvisioningViewEvt));
            return Q_HANDLED();
        }

        case Signals::CONFIG_LOADED_SIG:
        {
            preferences_ = Q_EVT_CAST(PreferencesEvt)->preferences;
            return tran(&DisplayAO::postSplash);
        }

        case Signals::DISPLAY_SHOW_ERROR_SIG:
        {
            return tran(&DisplayAO::error);
        }

        default:
        {
            return super(&DisplayAO::supervised);
        }
        }
    }

    Q_STATE_DEF(DisplayAO, error)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            renderScreen(DisplayScreen::error);
            return Q_HANDLED();
        }

        case Signals::CONFIG_LOADED_SIG:
        {
            preferences_ = Q_EVT_CAST(PreferencesEvt)->preferences;
            return tran(&DisplayAO::postSplash);
        }

        case Signals::DISPLAY_SHOW_FIRST_CONFIGURATION_SIG:
        {
            return tran(&DisplayAO::firstConfiguration);
        }

        case Signals::DISPLAY_SHOW_ERROR_SIG:
        {
            return Q_HANDLED();
        }

        default:
        {
            return super(&DisplayAO::supervised);
        }
        }
    }

    Q_STATE_DEF(DisplayAO, menu)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            logger_.debug("State: MENU");
            openView(View::menu);
            return Q_HANDLED();
        }

        case Signals::DISPLAY_INPUT_SIG:
        {
            const auto input = acceptInput(*e);
            if (input == InputEvent::select)
            {
                return mainMenuSelection_ == std::to_underlying(presentation::MainMenuItem::sensors)
                           ? tran(&DisplayAO::sensors)
                           : tran(&DisplayAO::settings);
            }
            if (input == InputEvent::home && preferences_.homeScreen != configuration::HomeScreen::mainMenu)
            {
                return tran(&DisplayAO::home);
            }
            moveSelection(mainMenuSelection_, DisplayScreen::mainMenu, input);
            return Q_HANDLED();
        }

        default:
        {
            return super(&DisplayAO::interactive);
        }
        }
    }

    Q_STATE_DEF(DisplayAO, sensors)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            openView(View::sensors);
            return Q_HANDLED();
        }

        case Signals::DISPLAY_INPUT_SIG:
        {
            const auto input = acceptInput(*e);
            if (input == InputEvent::back)
            {
                return tran(&DisplayAO::menu);
            }
            if (input == InputEvent::home)
            {
                return transitionToHomeScreen();
            }
            return Q_HANDLED();
        }

        default:
        {
            return super(&DisplayAO::interactive);
        }
        }
    }

    Q_STATE_DEF(DisplayAO, settings)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            openView(View::settings);
            return Q_HANDLED();
        }

        case Signals::DISPLAY_INPUT_SIG:
        {
            using presentation::SettingsItem;

            const auto input = acceptInput(*e);
            if (input == InputEvent::back)
            {
                return tran(&DisplayAO::menu);
            }
            if (input == InputEvent::home)
            {
                return transitionToHomeScreen();
            }
            if (input != InputEvent::select)
            {
                moveSelection(settingsSelection_, DisplayScreen::settings, input);
                return Q_HANDLED();
            }

            switch (static_cast<SettingsItem>(settingsSelection_))
            {
            case SettingsItem::homeScreen:
                return tran(&DisplayAO::homeScreenSettings);
            case SettingsItem::language:
                return tran(&DisplayAO::languageSettings);
            case SettingsItem::screensaver:
                return tran(&DisplayAO::screensaverSettings);
            case SettingsItem::reset:
                bus::publish<Signals::SYSTEM_RESET_REQ_SIG>(this);
                return Q_HANDLED();
            case SettingsItem::factoryReset:
                bus::publish<Signals::FACTORY_RESET_REQ_SIG>(this);
                return Q_HANDLED();
            case SettingsItem::update: // Pending OTA implementation.
            case SettingsItem::count:
            default:
                return Q_HANDLED();
            }
        }

        default:
        {
            return super(&DisplayAO::interactive);
        }
        }
    }

    Q_STATE_DEF(DisplayAO, screensaverSettings)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            screensaverSelection_ = menuIndex(preferences_.screensaverScreen);
            openView(View::screensaverSettings);
            return Q_HANDLED();
        }

        case Signals::DISPLAY_INPUT_SIG:
        {
            const auto input = acceptInput(*e);
            if (const auto result =
                    navigateSettingsPage(screensaverSelection_, DisplayScreen::screensaverSettings, input))
            {
                return *result;
            }
            preferences_.screensaverScreen =
                static_cast<configuration::ScreensaverScreen>(screensaverSelection_);
            publishPreferences();
            resetScreensaverTimer();
            return tran(&DisplayAO::settings);
        }

        default:
        {
            return super(&DisplayAO::interactive);
        }
        }
    }

    Q_STATE_DEF(DisplayAO, languageSettings)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            languageSelection_ = menuIndex(preferences_.language);
            openView(View::languageSettings);
            return Q_HANDLED();
        }

        case Signals::DISPLAY_INPUT_SIG:
        {
            const auto input = acceptInput(*e);
            if (const auto result =
                    navigateSettingsPage(languageSelection_, DisplayScreen::languageSettings, input))
            {
                return *result;
            }
            if (const auto selected = static_cast<configuration::Language>(languageSelection_);
                selected != preferences_.language)
            {
                preferences_.language = selected;
                publishPreferences();
            }
            return tran(&DisplayAO::settings);
        }

        default:
        {
            return super(&DisplayAO::interactive);
        }
        }
    }

    Q_STATE_DEF(DisplayAO, homeScreenSettings)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            homeScreenSelection_ = menuIndex(preferences_.homeScreen);
            openView(View::homeScreenSettings);
            return Q_HANDLED();
        }

        case Signals::DISPLAY_INPUT_SIG:
        {
            const auto input = acceptInput(*e);
            if (const auto result =
                    navigateSettingsPage(homeScreenSelection_, DisplayScreen::homeScreenSettings, input))
            {
                return *result;
            }
            preferences_.homeScreen = static_cast<configuration::HomeScreen>(homeScreenSelection_);
            publishPreferences();
            return tran(&DisplayAO::settings);
        }

        default:
        {
            return super(&DisplayAO::interactive);
        }
        }
    }

    Q_STATE_DEF(DisplayAO, home)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            openView(View::home);
            return Q_HANDLED();
        }

        case Signals::CONFIG_LOADED_SIG:
        {
            preferences_ = Q_EVT_CAST(PreferencesEvt)->preferences;
            resetScreensaverTimer();
            return transitionToHomeScreen(); // The main menu has a state of its own.
        }

        case Signals::DISPLAY_INPUT_SIG:
        {
            if (acceptInput(*e) == InputEvent::back)
            {
                return tran(&DisplayAO::menu);
            }
            return Q_HANDLED();
        }

        default:
        {
            return super(&DisplayAO::interactive);
        }
        }
    }

} // namespace runtime::actors
