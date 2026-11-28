#include "runtime/actors/display_ao/DisplayAO.hh"

#include <cstdio>
#include <runtime/actors/common/Signals.hh>

namespace runtime::actors
{
    namespace
    {
        // 3000 ticków przy 1 ms na tick QP.
        constexpr QP::QTimeEvtCtr TRANSITION_SCREEN_TICKS = 3000U;
        constexpr QP::QTimeEvtCtr INPUT_POLL_TICKS = 10U;

        std::uint8_t moveSelection(
            std::uint8_t selection,
            std::uint8_t itemCount,
            human_machine_interface::interface::DisplayInput input) noexcept
        {
            if (itemCount == 0U)
            {
                return 0U;
            }
            if (input == human_machine_interface::interface::DisplayInput::NEXT)
            {
                return static_cast<std::uint8_t>((selection + 1U) % itemCount);
            }
            if (input == human_machine_interface::interface::DisplayInput::PREVIOUS)
            {
                return selection == 0U
                           ? static_cast<std::uint8_t>(itemCount - 1U)
                           : static_cast<std::uint8_t>(selection - 1U);
            }
            return selection;
        }
    } // namespace

    DisplayAO::DisplayAO(human_machine_interface::interface::Display &display) noexcept
        : QP::QActive(Q_STATE_CAST(&DisplayAO::initial)),
          display_(display),
          transitionTimer_(this, static_cast<QP::QSignal>(Signals::TRANSITION_TIMEOUT_SIG), 0U),
          inputTimer_(this, static_cast<QP::QSignal>(Signals::DISPLAY_INPUT_POLL_SIG), 0U)
    {
    }

    Q_STATE_DEF(DisplayAO, initial)
    {
        (void)e;
        subscribe(static_cast<QP::QSignal>(Signals::CONFIG_LOADED_SIG));
        std::printf("[DisplayAO] Initializing DisplayAO\n");
        return tran(&DisplayAO::splash);
    }

    Q_STATE_DEF(DisplayAO, splash)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
            std::printf("[DisplayAO] State: SPLASH\n");
            return Q_HANDLED();

        case Q_INIT_SIG:
            std::printf("[DisplayAO] State: SPLASH - INIT\n");
            display_.showScreen(human_machine_interface::interface::DisplayScreen::SPLASH);
            return Q_HANDLED();

        case Signals::CONFIG_LOADED_SIG:
            std::printf("[DisplayAO] CONFIG_LOADED_SIG -> POST_SPLASH\n");
            return tran(&DisplayAO::postSplash);

        case Signals::DISPLAY_SHOW_FIRST_CONFIGURATION_SIG:
            std::printf("[DisplayAO] DISPLAY_SHOW_FIRST_CONFIGURATION_SIG\n");
            return tran(&DisplayAO::firstConfiguration);

        case Signals::DISPLAY_SHOW_MENU_SIG:
            std::printf("[DisplayAO] DISPLAY_SHOW_MENU_SIG\n");
            return tran(&DisplayAO::menu);

        default:
            return super(&QP::QHsm::top);
        }
    }

    Q_STATE_DEF(DisplayAO, postSplash)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
            std::printf("[DisplayAO] State: POST_SPLASH (3s)\n");
            display_.showScreen(human_machine_interface::interface::DisplayScreen::POST_SPLASH);
            transitionTimer_.armX(TRANSITION_SCREEN_TICKS, 0U);
            return Q_HANDLED();

        case Q_EXIT_SIG:
            transitionTimer_.disarm();
            return Q_HANDLED();

        case Signals::TRANSITION_TIMEOUT_SIG:
            std::printf("[DisplayAO] POST_SPLASH finished -> MENU\n");
            return tran(&DisplayAO::menu);

        case Signals::DISPLAY_SHOW_FIRST_CONFIGURATION_SIG:
            std::printf("[DisplayAO] DISPLAY_SHOW_FIRST_CONFIGURATION_SIG\n");
            return tran(&DisplayAO::firstConfiguration);

        default:
            return super(&QP::QHsm::top);
        }
    }

    Q_STATE_DEF(DisplayAO, firstConfiguration)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
            std::printf("[DisplayAO] State: FIRST_CONFIGURATION\n");
            display_.showScreen(human_machine_interface::interface::DisplayScreen::FIRST_CONFIGURATION);
            inputTimer_.armX(INPUT_POLL_TICKS, 0U);
            return Q_HANDLED();

        case Q_EXIT_SIG:
            inputTimer_.disarm();
            return Q_HANDLED();

        case Signals::DISPLAY_INPUT_POLL_SIG:
        {
            auto const input = display_.readInput();
            if (input == human_machine_interface::interface::DisplayInput::BACK)
            {
                return tran(&DisplayAO::menu);
            }
            if (input == human_machine_interface::interface::DisplayInput::HOME)
            {
                if (homeScreen_ == human_machine_interface::interface::DisplayScreen::MAIN_MENU)
                {
                    return tran(&DisplayAO::menu);
                }
                return tran(&DisplayAO::home);
            }
            inputTimer_.armX(INPUT_POLL_TICKS, 0U);
            return Q_HANDLED();
        }

        case Signals::DISPLAY_SHOW_MENU_SIG:
            return tran(&DisplayAO::menu);

        default:
            return super(&QP::QHsm::top);
        }
    }

    Q_STATE_DEF(DisplayAO, menu)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
            std::printf("[DisplayAO] State: MENU\n");
            display_.showScreen(
                human_machine_interface::interface::DisplayScreen::MAIN_MENU,
                mainMenuSelection_);
            inputTimer_.armX(INPUT_POLL_TICKS, 0U);
            return Q_HANDLED();

        case Q_EXIT_SIG:
            inputTimer_.disarm();
            return Q_HANDLED();

        case Signals::DISPLAY_INPUT_POLL_SIG:
        {
            auto const input = display_.readInput();
            mainMenuSelection_ = moveSelection(mainMenuSelection_, 2U, input);

            if (input == human_machine_interface::interface::DisplayInput::SELECT)
            {
                return mainMenuSelection_ == 0U ? tran(&DisplayAO::sensors) : tran(&DisplayAO::settings);
            }
            if (input == human_machine_interface::interface::DisplayInput::BACK)
            {
                inputTimer_.armX(INPUT_POLL_TICKS, 0U);
                return Q_HANDLED();
            }
            if (input == human_machine_interface::interface::DisplayInput::HOME)
            {
                if (homeScreen_ == human_machine_interface::interface::DisplayScreen::MAIN_MENU)
                {
                    inputTimer_.armX(INPUT_POLL_TICKS, 0U);
                    return Q_HANDLED();
                }
                return tran(&DisplayAO::home);
            }

            if (input == human_machine_interface::interface::DisplayInput::NEXT ||
                input == human_machine_interface::interface::DisplayInput::PREVIOUS)
            {
                display_.showScreen(
                    human_machine_interface::interface::DisplayScreen::MAIN_MENU,
                    mainMenuSelection_);
            }
            inputTimer_.armX(INPUT_POLL_TICKS, 0U);
            return Q_HANDLED();
        }

        case Signals::DISPLAY_SHOW_FIRST_CONFIGURATION_SIG:
            return tran(&DisplayAO::firstConfiguration);

        default:
            return super(&QP::QHsm::top);
        }
    }

    Q_STATE_DEF(DisplayAO, sensors)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
            display_.showScreen(human_machine_interface::interface::DisplayScreen::SENSORS);
            inputTimer_.armX(INPUT_POLL_TICKS, 0U);
            return Q_HANDLED();

        case Q_EXIT_SIG:
            inputTimer_.disarm();
            return Q_HANDLED();

        case Signals::DISPLAY_INPUT_POLL_SIG:
        {
            auto const input = display_.readInput();
            if (input == human_machine_interface::interface::DisplayInput::BACK)
            {
                return tran(&DisplayAO::menu);
            }
            if (input == human_machine_interface::interface::DisplayInput::HOME)
            {
                if (homeScreen_ == human_machine_interface::interface::DisplayScreen::MAIN_MENU)
                {
                    return tran(&DisplayAO::menu);
                }
                return tran(&DisplayAO::home);
            }
            inputTimer_.armX(INPUT_POLL_TICKS, 0U);
            return Q_HANDLED();
        }

        default:
            return super(&QP::QHsm::top);
        }
    }

    Q_STATE_DEF(DisplayAO, settings)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
            display_.showScreen(
                human_machine_interface::interface::DisplayScreen::SETTINGS,
                settingsSelection_);
            inputTimer_.armX(INPUT_POLL_TICKS, 0U);
            return Q_HANDLED();

        case Q_EXIT_SIG:
            inputTimer_.disarm();
            return Q_HANDLED();

        case Signals::DISPLAY_INPUT_POLL_SIG:
        {
            auto const input = display_.readInput();
            settingsSelection_ = moveSelection(settingsSelection_, 4U, input);

            if (input == human_machine_interface::interface::DisplayInput::SELECT &&
                settingsSelection_ == 0U)
            {
                homeScreenSelection_ = homeScreen_ == human_machine_interface::interface::DisplayScreen::MAIN_MENU
                                           ? 0U
                                       : homeScreen_ == human_machine_interface::interface::DisplayScreen::SENSORS
                                           ? 1U
                                           : 2U;
                return tran(&DisplayAO::homeScreenSettings);
            }
            if (input == human_machine_interface::interface::DisplayInput::BACK)
            {
                return tran(&DisplayAO::menu);
            }
            if (input == human_machine_interface::interface::DisplayInput::HOME)
            {
                if (homeScreen_ == human_machine_interface::interface::DisplayScreen::MAIN_MENU)
                {
                    return tran(&DisplayAO::menu);
                }
                return tran(&DisplayAO::home);
            }

            if (input == human_machine_interface::interface::DisplayInput::NEXT ||
                input == human_machine_interface::interface::DisplayInput::PREVIOUS)
            {
                display_.showScreen(
                    human_machine_interface::interface::DisplayScreen::SETTINGS,
                    settingsSelection_);
            }
            inputTimer_.armX(INPUT_POLL_TICKS, 0U);
            return Q_HANDLED();
        }

        default:
            return super(&QP::QHsm::top);
        }
    }

    Q_STATE_DEF(DisplayAO, homeScreenSettings)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
            display_.showScreen(
                human_machine_interface::interface::DisplayScreen::HOME_SCREEN_SETTINGS,
                homeScreenSelection_);
            inputTimer_.armX(INPUT_POLL_TICKS, 0U);
            return Q_HANDLED();

        case Q_EXIT_SIG:
            inputTimer_.disarm();
            return Q_HANDLED();

        case Signals::DISPLAY_INPUT_POLL_SIG:
        {
            auto const input = display_.readInput();
            homeScreenSelection_ = moveSelection(homeScreenSelection_, 3U, input);

            if (input == human_machine_interface::interface::DisplayInput::SELECT)
            {
                switch (homeScreenSelection_)
                {
                case 0U:
                    homeScreen_ = human_machine_interface::interface::DisplayScreen::MAIN_MENU;
                    break;
                case 1U:
                    homeScreen_ = human_machine_interface::interface::DisplayScreen::SENSORS;
                    break;
                default:
                    homeScreen_ = human_machine_interface::interface::DisplayScreen::TANK_LEVEL;
                    break;
                }
                return tran(&DisplayAO::settings);
            }
            if (input == human_machine_interface::interface::DisplayInput::BACK)
            {
                return tran(&DisplayAO::menu);
            }
            if (input == human_machine_interface::interface::DisplayInput::HOME)
            {
                if (homeScreen_ == human_machine_interface::interface::DisplayScreen::MAIN_MENU)
                {
                    return tran(&DisplayAO::menu);
                }
                return tran(&DisplayAO::home);
            }

            if (input == human_machine_interface::interface::DisplayInput::NEXT ||
                input == human_machine_interface::interface::DisplayInput::PREVIOUS)
            {
                display_.showScreen(
                    human_machine_interface::interface::DisplayScreen::HOME_SCREEN_SETTINGS,
                    homeScreenSelection_);
            }
            inputTimer_.armX(INPUT_POLL_TICKS, 0U);
            return Q_HANDLED();
        }

        default:
            return super(&QP::QHsm::top);
        }
    }

    Q_STATE_DEF(DisplayAO, home)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
            display_.showScreen(homeScreen_);
            inputTimer_.armX(INPUT_POLL_TICKS, 0U);
            return Q_HANDLED();

        case Q_EXIT_SIG:
            inputTimer_.disarm();
            return Q_HANDLED();

        case Signals::DISPLAY_INPUT_POLL_SIG:
        {
            auto const input = display_.readInput();
            if (input == human_machine_interface::interface::DisplayInput::BACK)
            {
                return tran(&DisplayAO::menu);
            }
            inputTimer_.armX(INPUT_POLL_TICKS, 0U);
            return Q_HANDLED();
        }

        default:
            return super(&QP::QHsm::top);
        }
    }

} // namespace runtime::actors