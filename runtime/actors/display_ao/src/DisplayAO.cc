#include "runtime/actors/display_ao/DisplayAO.hh"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <optional>
#include <ranges>
#include <utility>
#include <runtime/actors/common/EventBus.hh>
#include <runtime/actors/common/TimeTicks.hh>

namespace runtime::actors
{
    namespace
    {
        using namespace std::chrono_literals;

        constexpr QP::QTimeEvtCtr TRANSITION_SCREEN_TICKS = toQpTicks(3s);
        constexpr QP::QTimeEvtCtr INPUT_POLL_TICKS = toQpTicks(10ms);
        constexpr QP::QTimeEvtCtr SCREENSAVER_TIMEOUT_TICKS = toQpTicks(1min);
        constexpr std::uint8_t SCREENSAVER_OPTION_COUNT =
            std::to_underlying(configuration::ScreensaverScreen::count);
        constexpr std::uint8_t HOME_SCREEN_OPTION_COUNT =
            std::to_underlying(configuration::HomeScreen::count);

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

        struct LanguageTranslations
        {
            const char *languageName;
            const char *errorTitle;
            const char *checkSystemStatus;
            const char *starting;
            const char *systemReady;
            const char *mainMenuTitle;
            const char *sensorsTitle;
            const char *slaveReadings;
            const char *noSensorData;
            const char *settingsTitle;
            const char *screensaverTitle;
            const char *languageTitle;
            const char *homeScreenTitle;
            const char *tankLevelTitle;
            std::array<const char *, 2U> mainMenuItems;
            std::array<const char *, 6U> settingsMenuItems;
            std::array<const char *, 3U> screensaverOptions;
            std::array<const char *, 3U> homeScreenMenuItems;
        };

        constexpr const char *PRODUCT_NAME = "CESSPOOL";

        // Order must match configuration::Language enum values.
        constexpr std::array LANGUAGE_TRANSLATIONS{
            LanguageTranslations{
                .languageName = "English",
                .errorTitle = "ERROR",
                .checkSystemStatus = "Check system status",
                .starting = "Starting...",
                .systemReady = "System ready",
                .mainMenuTitle = "MAIN MENU",
                .sensorsTitle = "SENSORS",
                .slaveReadings = "Slave readings",
                .noSensorData = "No sensor data",
                .settingsTitle = "SETTINGS",
                .screensaverTitle = "SCREENSAVER",
                .languageTitle = "LANGUAGE",
                .homeScreenTitle = "HOME SCREEN",
                .tankLevelTitle = "TANK LEVEL",
                .mainMenuItems = {"Sensors", "Settings"},
                .settingsMenuItems = {"Home screen", "Language", "Screensaver", "Reset", "Factory reset", "Update"},
                .screensaverOptions = {"Disabled", "Sensors", "Tank level"},
                .homeScreenMenuItems = {"Main menu", "Sensors", "Tank level"}},
            LanguageTranslations{
                .languageName = "Polski",
                .errorTitle = "BLAD",
                .checkSystemStatus = "Sprawdz system",
                .starting = "Uruchamianie...",
                .systemReady = "System gotowy",
                .mainMenuTitle = "MENU GLOWNE",
                .sensorsTitle = "CZUJNIKI",
                .slaveReadings = "Odczyty modulow",
                .noSensorData = "Brak danych",
                .settingsTitle = "USTAWIENIA",
                .screensaverTitle = "WYGASZACZ",
                .languageTitle = "JEZYK",
                .homeScreenTitle = "EKRAN GLOWNY",
                .tankLevelTitle = "POZIOM ZBIORNIKA",
                .mainMenuItems = {"Czujniki", "Ustawienia"},
                .settingsMenuItems = {"Ekran glowny", "Jezyk", "Wygaszacz", "Resetuj", "Reset fabryczny", "Aktualizacja"},
                .screensaverOptions = {"Wylaczony", "Czujniki", "Poziom zbiornika"},
                .homeScreenMenuItems = {"Menu glowne", "Czujniki", "Poziom zbiornika"}}};

        constexpr std::uint8_t SETTINGS_OPTION_COUNT =
            static_cast<std::uint8_t>(LANGUAGE_TRANSLATIONS[0U].settingsMenuItems.size());
        static_assert(
            LANGUAGE_TRANSLATIONS[0U].screensaverOptions.size() == SCREENSAVER_OPTION_COUNT);
        static_assert(
            LANGUAGE_TRANSLATIONS[0U].homeScreenMenuItems.size() == HOME_SCREEN_OPTION_COUNT);

        constexpr bool allSet(const auto &items)
        {
            return std::ranges::all_of(items, [](const char *text)
                                       { return text != nullptr; });
        }

        constexpr bool isComplete(const LanguageTranslations &translations)
        {
            const std::array singleTexts{
                translations.languageName,
                translations.errorTitle,
                translations.checkSystemStatus,
                translations.starting,
                translations.systemReady,
                translations.mainMenuTitle,
                translations.sensorsTitle,
                translations.slaveReadings,
                translations.noSensorData,
                translations.settingsTitle,
                translations.screensaverTitle,
                translations.languageTitle,
                translations.homeScreenTitle,
                translations.tankLevelTitle};

            return allSet(singleTexts) &&
                   allSet(translations.mainMenuItems) &&
                   allSet(translations.settingsMenuItems) &&
                   allSet(translations.screensaverOptions) &&
                   allSet(translations.homeScreenMenuItems);
        }

        static_assert(
            std::ranges::all_of(LANGUAGE_TRANSLATIONS, isComplete),
            "Translation entries must be complete for all languages");

        constexpr auto LANGUAGE_NAMES = []
        {
            std::array<const char *, LANGUAGE_TRANSLATIONS.size()> names{};
            for (std::size_t index = 0U; index < names.size(); ++index)
            {
                names[index] = LANGUAGE_TRANSLATIONS[index].languageName;
            }
            return names;
        }();

        constexpr std::uint8_t LANGUAGE_COUNT =
            std::to_underlying(configuration::Language::count);
        static_assert(LANGUAGE_TRANSLATIONS.size() == LANGUAGE_COUNT);

        const LanguageTranslations &translationsFor(configuration::Language language) noexcept
        {
            const auto index = static_cast<std::size_t>(std::to_underlying(language));
            return index < LANGUAGE_TRANSLATIONS.size()
                       ? LANGUAGE_TRANSLATIONS[index]
                       : LANGUAGE_TRANSLATIONS[0U];
        }

        std::uint8_t languageIndex(configuration::Language language) noexcept
        {
            const auto index = std::to_underlying(language);
            return index < LANGUAGE_TRANSLATIONS.size() ? index : 0U;
        }

        std::optional<human_machine_interface::interface::DisplayScreen> screensaverTarget(
            configuration::ScreensaverScreen screen) noexcept
        {
            using human_machine_interface::interface::DisplayScreen;

            switch (screen)
            {
            case configuration::ScreensaverScreen::disabled:
            case configuration::ScreensaverScreen::count:
                return std::nullopt;
            case configuration::ScreensaverScreen::sensors:
                return DisplayScreen::SENSORS;
            case configuration::ScreensaverScreen::tank_level:
                return DisplayScreen::TANK_LEVEL;
            default:
                return std::nullopt;
            }
        }

        configuration::HomeScreen toConfigurationHomeScreen(
            human_machine_interface::interface::DisplayScreen screen) noexcept
        {
            using DisplayScreen = human_machine_interface::interface::DisplayScreen;

            if (screen == DisplayScreen::MAIN_MENU)
            {
                return configuration::HomeScreen::main_menu;
            }
            if (screen == DisplayScreen::SENSORS)
            {
                return configuration::HomeScreen::sensors;
            }
            return configuration::HomeScreen::tank_level;
        }

        human_machine_interface::interface::DisplayScreen toDisplayHomeScreen(
            configuration::HomeScreen screen) noexcept
        {
            using DisplayScreen = human_machine_interface::interface::DisplayScreen;

            switch (screen)
            {
            case configuration::HomeScreen::main_menu:
                return DisplayScreen::MAIN_MENU;
            case configuration::HomeScreen::sensors:
                return DisplayScreen::SENSORS;
            case configuration::HomeScreen::tank_level:
            case configuration::HomeScreen::count:
            default:
                return DisplayScreen::TANK_LEVEL;
            }
        }

        std::uint8_t homeScreenSelectionIndex(
            human_machine_interface::interface::DisplayScreen screen) noexcept
        {
            return std::to_underlying(toConfigurationHomeScreen(screen));
        }

        human_machine_interface::interface::DisplayContent localizeScreen(
            human_machine_interface::interface::DisplayScreen screen,
            configuration::Language language) noexcept
        {
            using DisplayScreen = human_machine_interface::interface::DisplayScreen;
            const auto &translations = translationsFor(language);
            human_machine_interface::interface::DisplayContent content{};

            switch (screen)
            {
            case DisplayScreen::ERROR:
                content.title = translations.errorTitle;
                content.firstLine = translations.checkSystemStatus;
                break;
            case DisplayScreen::SPLASH:
                content.title = PRODUCT_NAME;
                content.firstLine = translations.starting;
                break;
            case DisplayScreen::POST_SPLASH:
                content.title = PRODUCT_NAME;
                content.firstLine = translations.systemReady;
                break;
            case DisplayScreen::MAIN_MENU:
                content.title = translations.mainMenuTitle;
                content.menuItems = translations.mainMenuItems;
                break;
            case DisplayScreen::SENSORS:
                content.title = translations.sensorsTitle;
                content.firstLine = translations.slaveReadings;
                content.secondLine = translations.noSensorData;
                break;
            case DisplayScreen::SETTINGS:
                content.title = translations.settingsTitle;
                content.menuItems = translations.settingsMenuItems;
                break;
            case DisplayScreen::SCREENSAVER_SETTINGS:
                content.title = translations.screensaverTitle;
                content.menuItems = translations.screensaverOptions;
                break;
            case DisplayScreen::LANGUAGE_SETTINGS:
                content.title = translations.languageTitle;
                content.menuItems = LANGUAGE_NAMES;
                break;
            case DisplayScreen::HOME_SCREEN_SETTINGS:
                content.title = translations.homeScreenTitle;
                content.menuItems = translations.homeScreenMenuItems;
                break;
            case DisplayScreen::TANK_LEVEL:
                content.title = translations.tankLevelTitle;
                content.firstLine = translations.noSensorData;
                break;
            case DisplayScreen::FIRST_CONFIGURATION:
                content.title = PRODUCT_NAME;
                break;
            default:
                break;
            }

            return content;
        }
    } // namespace

    DisplayAO::DisplayAO(
        human_machine_interface::interface::Display &display,
        observability::logs::LogEmitter logEmitter) noexcept
        : QP::QActive(Q_STATE_CAST(&DisplayAO::initial)),
          display_(display),
          logger_(observability::logs::scopes::DISPLAY_AO, logEmitter),
          transitionTimer_(this, std::to_underlying(Signals::TRANSITION_TIMEOUT_SIG), 0U),
          inputTimer_(this, std::to_underlying(Signals::DISPLAY_INPUT_POLL_SIG), 0U),
          screensaverTimer_(this, std::to_underlying(Signals::SCREENSAVER_TIMEOUT_SIG), 0U)
    {
    }

    void DisplayAO::renderScreen(
        human_machine_interface::interface::DisplayScreen screen,
        std::uint8_t selectedItem)
    {
        display_.showScreen(screen, localizeScreen(screen, language_), selectedItem);
    }

    void DisplayAO::renderActiveView()
    {
        using human_machine_interface::interface::DisplayScreen;

        switch (activeView_)
        {
        case View::menu:
            renderScreen(DisplayScreen::MAIN_MENU, mainMenuSelection_);
            break;
        case View::sensors:
            renderScreen(DisplayScreen::SENSORS);
            break;
        case View::settings:
            renderScreen(DisplayScreen::SETTINGS, settingsSelection_);
            break;
        case View::screensaverSettings:
            renderScreen(DisplayScreen::SCREENSAVER_SETTINGS, screensaverSelection_);
            break;
        case View::languageSettings:
            renderScreen(DisplayScreen::LANGUAGE_SETTINGS, languageSelection_);
            break;
        case View::homeScreenSettings:
            renderScreen(DisplayScreen::HOME_SCREEN_SETTINGS, homeScreenSelection_);
            break;
        case View::home:
            renderScreen(homeScreen_);
            break;
        default:
            break;
        }
    }

    void DisplayAO::applyConfiguration(ConfigurationSettingsEvt const &settings) noexcept
    {
        language_ = settings.language;
        screensaverScreen_ = settings.screensaverScreen;
        homeScreen_ = toDisplayHomeScreen(settings.homeScreen);
    }

    void DisplayAO::publishConfigurationUpdate()
    {
        bus::publish<Signals::CONFIG_CHANGED_SIG>(
            this,
            [this](ConfigurationSettingsEvt &event) noexcept
            {
                event.language = language_;
                event.screensaverScreen = screensaverScreen_;
                event.homeScreen = toConfigurationHomeScreen(homeScreen_);
            });
    }

    void DisplayAO::publishSystemResetRequest()
    {
        bus::publish<Signals::SYSTEM_RESET_REQ_SIG>(this);
    }

    void DisplayAO::publishFactoryResetRequest()
    {
        bus::publish<Signals::FACTORY_RESET_REQ_SIG>(this);
    }

    void DisplayAO::resetScreensaverTimer()
    {
        if (screensaverTarget(screensaverScreen_).has_value())
        {
            screensaverTimer_.rearm(SCREENSAVER_TIMEOUT_TICKS);
        }
        else
        {
            screensaverTimer_.disarm();
        }
    }

    QP::QState DisplayAO::transitionToHomeScreen()
    {
        if (homeScreen_ == human_machine_interface::interface::DisplayScreen::MAIN_MENU)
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
            return tran(&DisplayAO::home);
        default:
            return tran(&DisplayAO::menu);
        }
    }

    human_machine_interface::interface::DisplayInput DisplayAO::readOperationalInput()
    {
        const auto input = display_.readInput();
        if (input != human_machine_interface::interface::DisplayInput::NONE)
        {
            resetScreensaverTimer();
        }
        return input;
    }

    Q_STATE_DEF(DisplayAO, initial)
    {
        (void)e;
        bus::subscribe<Signals::CONFIG_LOADED_SIG>(*this);
        bus::subscribe<Signals::DISPLAY_SHOW_FIRST_CONFIGURATION_SIG>(*this);
        bus::subscribe<Signals::DISPLAY_SHOW_ERROR_SIG>(*this);
        bus::subscribe<Signals::DISPLAY_SHOW_MENU_SIG>(*this);
        logger_.info("Initializing DisplayAO");
        return tran(&DisplayAO::splash);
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
            renderScreen(human_machine_interface::interface::DisplayScreen::SPLASH);
            return Q_HANDLED();
        }

        case Signals::CONFIG_LOADED_SIG:
        {
            logger_.info("CONFIG_LOADED_SIG -> POST_SPLASH");
            applyConfiguration(*Q_EVT_CAST(ConfigurationSettingsEvt));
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

        case Signals::DISPLAY_SHOW_MENU_SIG:
        {
            logger_.info("DISPLAY_SHOW_MENU_SIG");
            return tran(&DisplayAO::operational);
        }

        default:
        {
            return super(&QP::QHsm::top);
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
            renderScreen(human_machine_interface::interface::DisplayScreen::POST_SPLASH);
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
            applyConfiguration(*Q_EVT_CAST(ConfigurationSettingsEvt));
            renderScreen(human_machine_interface::interface::DisplayScreen::POST_SPLASH);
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
            return super(&QP::QHsm::top);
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

        case Signals::DISPLAY_SHOW_MENU_SIG:
        {
            return tran(&DisplayAO::menu);
        }

        default:
        {
            return super(&QP::QHsm::top);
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
            if (!screensaverTarget(screensaverScreen_).has_value())
            {
                return Q_HANDLED();
            }
            screensaverReturnView_ = activeView_;
            return tran(&DisplayAO::screensaver);
        }

        case Signals::CONFIG_LOADED_SIG:
        {
            applyConfiguration(*Q_EVT_CAST(ConfigurationSettingsEvt));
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
            const auto target = screensaverTarget(screensaverScreen_);
            if (target.has_value())
            {
                renderScreen(target.value());
            }
            inputTimer_.armX(INPUT_POLL_TICKS, 0U);
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            inputTimer_.disarm();
            return Q_HANDLED();
        }

        case Signals::CONFIG_LOADED_SIG:
        {
            applyConfiguration(*Q_EVT_CAST(ConfigurationSettingsEvt));
            const auto target = screensaverTarget(screensaverScreen_);
            if (!target.has_value())
            {
                return returnToScreensaverView();
            }
            renderScreen(target.value());
            return Q_HANDLED();
        }

        case Signals::DISPLAY_INPUT_POLL_SIG:
        {
            const auto input = display_.readInput();
            if (input != human_machine_interface::interface::DisplayInput::NONE)
            {
                return returnToScreensaverView();
            }
            inputTimer_.armX(INPUT_POLL_TICKS, 0U);
            return Q_HANDLED();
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
            renderScreen(human_machine_interface::interface::DisplayScreen::FIRST_CONFIGURATION);
            return Q_HANDLED();
        }

        case Signals::DISPLAY_SHOW_MENU_SIG:
        {
            return tran(&DisplayAO::operational);
        }

        case Signals::CONFIG_LOADED_SIG:
        {
            applyConfiguration(*Q_EVT_CAST(ConfigurationSettingsEvt));
            return tran(&DisplayAO::postSplash);
        }

        case Signals::DISPLAY_SHOW_ERROR_SIG:
        {
            return tran(&DisplayAO::error);
        }

        default:
        {
            return super(&QP::QHsm::top);
        }
        }
    }

    Q_STATE_DEF(DisplayAO, error)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            renderScreen(human_machine_interface::interface::DisplayScreen::ERROR);
            return Q_HANDLED();
        }

        case Signals::CONFIG_LOADED_SIG:
        {
            applyConfiguration(*Q_EVT_CAST(ConfigurationSettingsEvt));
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
            return super(&QP::QHsm::top);
        }
        }
    }

    Q_STATE_DEF(DisplayAO, menu)
    {
        switch (e->sig)
        {
        case Q_ENTRY_SIG:
        {
            activeView_ = View::menu;
            logger_.debug("State: MENU");
            renderScreen(
                human_machine_interface::interface::DisplayScreen::MAIN_MENU,
                mainMenuSelection_);
            inputTimer_.armX(INPUT_POLL_TICKS, 0U);
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            inputTimer_.disarm();
            return Q_HANDLED();
        }

        case Signals::DISPLAY_INPUT_POLL_SIG:
        {
            auto const input = readOperationalInput();
            mainMenuSelection_ = moveSelection(mainMenuSelection_, 2U, input);

            if (input == human_machine_interface::interface::DisplayInput::SELECT)
            {
                return mainMenuSelection_ == 0U ? tran(&DisplayAO::sensors) : tran(&DisplayAO::settings);
            }
            if (input == human_machine_interface::interface::DisplayInput::HOME &&
                homeScreen_ != human_machine_interface::interface::DisplayScreen::MAIN_MENU)
            {
                return tran(&DisplayAO::home);
            }
            if (input == human_machine_interface::interface::DisplayInput::NEXT ||
                input == human_machine_interface::interface::DisplayInput::PREVIOUS)
            {
                renderScreen(
                    human_machine_interface::interface::DisplayScreen::MAIN_MENU,
                    mainMenuSelection_);
            }
            inputTimer_.armX(INPUT_POLL_TICKS, 0U);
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
            activeView_ = View::sensors;
            renderScreen(human_machine_interface::interface::DisplayScreen::SENSORS);
            inputTimer_.armX(INPUT_POLL_TICKS, 0U);
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            inputTimer_.disarm();
            return Q_HANDLED();
        }

        case Signals::DISPLAY_INPUT_POLL_SIG:
        {
            auto const input = readOperationalInput();
            if (input == human_machine_interface::interface::DisplayInput::BACK)
            {
                return tran(&DisplayAO::menu);
            }
            if (input == human_machine_interface::interface::DisplayInput::HOME)
            {
                return transitionToHomeScreen();
            }
            inputTimer_.armX(INPUT_POLL_TICKS, 0U);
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
            activeView_ = View::settings;
            renderScreen(
                human_machine_interface::interface::DisplayScreen::SETTINGS,
                settingsSelection_);
            inputTimer_.armX(INPUT_POLL_TICKS, 0U);
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            inputTimer_.disarm();
            return Q_HANDLED();
        }

        case Signals::DISPLAY_INPUT_POLL_SIG:
        {
            auto const input = readOperationalInput();
            settingsSelection_ = moveSelection(settingsSelection_, SETTINGS_OPTION_COUNT, input);

            if (input == human_machine_interface::interface::DisplayInput::SELECT)
            {
                switch (settingsSelection_)
                {
                case 0U:
                    return tran(&DisplayAO::homeScreenSettings);
                case 1U:
                    return tran(&DisplayAO::languageSettings);
                case 2U:
                    return tran(&DisplayAO::screensaverSettings);
                case 3U:
                    publishSystemResetRequest();
                    inputTimer_.armX(INPUT_POLL_TICKS, 0U);
                    return Q_HANDLED();
                case 4U:
                    publishFactoryResetRequest();
                    inputTimer_.armX(INPUT_POLL_TICKS, 0U);
                    return Q_HANDLED();
                default:
                    // Update (5) pending OTA implementation.
                    inputTimer_.armX(INPUT_POLL_TICKS, 0U);
                    return Q_HANDLED();
                }
            }
            if (input == human_machine_interface::interface::DisplayInput::BACK)
            {
                return tran(&DisplayAO::menu);
            }
            if (input == human_machine_interface::interface::DisplayInput::HOME)
            {
                return transitionToHomeScreen();
            }
            if (input == human_machine_interface::interface::DisplayInput::NEXT ||
                input == human_machine_interface::interface::DisplayInput::PREVIOUS)
            {
                renderScreen(
                    human_machine_interface::interface::DisplayScreen::SETTINGS,
                    settingsSelection_);
            }
            inputTimer_.armX(INPUT_POLL_TICKS, 0U);
            return Q_HANDLED();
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
            activeView_ = View::screensaverSettings;
            const auto selectedScreen = std::to_underlying(screensaverScreen_);
            screensaverSelection_ = selectedScreen < SCREENSAVER_OPTION_COUNT ? selectedScreen : 0U;
            renderScreen(
                human_machine_interface::interface::DisplayScreen::SCREENSAVER_SETTINGS,
                screensaverSelection_);
            inputTimer_.armX(INPUT_POLL_TICKS, 0U);
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            inputTimer_.disarm();
            return Q_HANDLED();
        }

        case Signals::DISPLAY_INPUT_POLL_SIG:
        {
            const auto input = readOperationalInput();
            screensaverSelection_ = moveSelection(screensaverSelection_, SCREENSAVER_OPTION_COUNT, input);

            if (input == human_machine_interface::interface::DisplayInput::SELECT)
            {
                screensaverScreen_ =
                    static_cast<configuration::ScreensaverScreen>(screensaverSelection_);
                publishConfigurationUpdate();
                resetScreensaverTimer();
                return tran(&DisplayAO::settings);
            }
            if (input == human_machine_interface::interface::DisplayInput::BACK)
            {
                return tran(&DisplayAO::settings);
            }
            if (input == human_machine_interface::interface::DisplayInput::HOME)
            {
                return transitionToHomeScreen();
            }
            if (input == human_machine_interface::interface::DisplayInput::NEXT ||
                input == human_machine_interface::interface::DisplayInput::PREVIOUS)
            {
                renderScreen(
                    human_machine_interface::interface::DisplayScreen::SCREENSAVER_SETTINGS,
                    screensaverSelection_);
            }
            inputTimer_.armX(INPUT_POLL_TICKS, 0U);
            return Q_HANDLED();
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
            activeView_ = View::languageSettings;
            languageSelection_ = languageIndex(language_);
            renderScreen(
                human_machine_interface::interface::DisplayScreen::LANGUAGE_SETTINGS,
                languageSelection_);
            inputTimer_.armX(INPUT_POLL_TICKS, 0U);
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            inputTimer_.disarm();
            return Q_HANDLED();
        }

        case Signals::DISPLAY_INPUT_POLL_SIG:
        {
            auto const input = readOperationalInput();
            languageSelection_ = moveSelection(languageSelection_, LANGUAGE_COUNT, input);

            if (input == human_machine_interface::interface::DisplayInput::SELECT)
            {
                const auto selectedLanguage =
                    static_cast<configuration::Language>(languageSelection_);
                if (selectedLanguage != language_)
                {
                    language_ = selectedLanguage;
                    publishConfigurationUpdate();
                }
                return tran(&DisplayAO::settings);
            }
            if (input == human_machine_interface::interface::DisplayInput::BACK)
            {
                return tran(&DisplayAO::settings);
            }
            if (input == human_machine_interface::interface::DisplayInput::HOME)
            {
                return transitionToHomeScreen();
            }
            if (input == human_machine_interface::interface::DisplayInput::NEXT ||
                input == human_machine_interface::interface::DisplayInput::PREVIOUS)
            {
                renderScreen(
                    human_machine_interface::interface::DisplayScreen::LANGUAGE_SETTINGS,
                    languageSelection_);
            }
            inputTimer_.armX(INPUT_POLL_TICKS, 0U);
            return Q_HANDLED();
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
            activeView_ = View::homeScreenSettings;
            homeScreenSelection_ = homeScreenSelectionIndex(homeScreen_);
            renderScreen(
                human_machine_interface::interface::DisplayScreen::HOME_SCREEN_SETTINGS,
                homeScreenSelection_);
            inputTimer_.armX(INPUT_POLL_TICKS, 0U);
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            inputTimer_.disarm();
            return Q_HANDLED();
        }

        case Signals::DISPLAY_INPUT_POLL_SIG:
        {
            auto const input = readOperationalInput();
            homeScreenSelection_ = moveSelection(homeScreenSelection_, HOME_SCREEN_OPTION_COUNT, input);

            if (input == human_machine_interface::interface::DisplayInput::SELECT)
            {
                homeScreen_ = toDisplayHomeScreen(
                    static_cast<configuration::HomeScreen>(homeScreenSelection_));
                publishConfigurationUpdate();
                return tran(&DisplayAO::settings);
            }
            if (input == human_machine_interface::interface::DisplayInput::BACK)
            {
                return tran(&DisplayAO::settings);
            }
            if (input == human_machine_interface::interface::DisplayInput::HOME)
            {
                return transitionToHomeScreen();
            }
            if (input == human_machine_interface::interface::DisplayInput::NEXT ||
                input == human_machine_interface::interface::DisplayInput::PREVIOUS)
            {
                renderScreen(
                    human_machine_interface::interface::DisplayScreen::HOME_SCREEN_SETTINGS,
                    homeScreenSelection_);
            }
            inputTimer_.armX(INPUT_POLL_TICKS, 0U);
            return Q_HANDLED();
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
            activeView_ = View::home;
            renderScreen(homeScreen_);
            inputTimer_.armX(INPUT_POLL_TICKS, 0U);
            return Q_HANDLED();
        }

        case Q_EXIT_SIG:
        {
            inputTimer_.disarm();
            return Q_HANDLED();
        }

        case Signals::DISPLAY_INPUT_POLL_SIG:
        {
            auto const input = readOperationalInput();
            if (input == human_machine_interface::interface::DisplayInput::BACK)
            {
                return tran(&DisplayAO::menu);
            }
            inputTimer_.armX(INPUT_POLL_TICKS, 0U);
            return Q_HANDLED();
        }

        default:
        {
            return super(&DisplayAO::interactive);
        }
        }
    }

} // namespace runtime::actors
