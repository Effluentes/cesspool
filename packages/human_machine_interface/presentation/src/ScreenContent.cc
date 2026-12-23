#include <human_machine_interface/presentation/ScreenContent.hh>

#include <human_machine_interface/presentation/Menu.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace human_machine_interface::presentation
{
    namespace
    {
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
            const char *setupTitle;
            const char *bluetoothCode;
            const char *bluetoothUnavailable;
            const char *retrying;
            const char *enterWifiInApp;
            const char *connectingWifi;
            const char *savingSettings;
            const char *wifiConnected;
            const char *invalidData;
            const char *invalidServer;
            const char *wrongPassword;
            const char *networkNotFound;
            const char *connectionFailed;
            const char *saveFailed;
            const char *claimTitle;
            const char *claimHint;
            std::array<const char *, 2U> mainMenuItems;
            std::array<const char *, 6U> settingsMenuItems;
            std::array<const char *, 3U> screensaverOptions;
            std::array<const char *, 3U> homeScreenMenuItems;
        };

        constexpr const char *PRODUCT_NAME = "CESSPOOL";

        // Order must match configuration::settings::Language enum values.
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
                .setupTitle = "SETUP",
                .bluetoothCode = "Bluetooth code:",
                .bluetoothUnavailable = "Bluetooth error",
                .retrying = "Retrying...",
                .enterWifiInApp = "Enter Wi-Fi in app",
                .connectingWifi = "Connecting Wi-Fi...",
                .savingSettings = "Saving...",
                .wifiConnected = "Wi-Fi connected",
                .invalidData = "Invalid data",
                .invalidServer = "Bad server address",
                .wrongPassword = "Wrong password",
                .networkNotFound = "Network not found",
                .connectionFailed = "Connection failed",
                .saveFailed = "Save failed",
                .claimTitle = "ADD DEVICE",
                .claimHint = "Code for website:",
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
                .setupTitle = "KONFIGURACJA",
                .bluetoothCode = "Kod Bluetooth:",
                .bluetoothUnavailable = "Blad Bluetooth",
                .retrying = "Ponawianie...",
                .enterWifiInApp = "Podaj Wi-Fi w app",
                .connectingWifi = "Laczenie z Wi-Fi...",
                .savingSettings = "Zapisywanie...",
                .wifiConnected = "Polaczono z Wi-Fi",
                .invalidData = "Bledne dane",
                .invalidServer = "Zly adres serwera",
                .wrongPassword = "Zle haslo",
                .networkNotFound = "Brak takiej sieci",
                .connectionFailed = "Blad polaczenia",
                .saveFailed = "Blad zapisu",
                .claimTitle = "DODAJ URZADZENIE",
                .claimHint = "Kod na stronie:",
                .mainMenuItems = {"Czujniki", "Ustawienia"},
                .settingsMenuItems = {"Ekran glowny", "Jezyk", "Wygaszacz", "Resetuj", "Reset fabryczny", "Aktualizacja"},
                .screensaverOptions = {"Wylaczony", "Czujniki", "Poziom zbiornika"},
                .homeScreenMenuItems = {"Menu glowne", "Czujniki", "Poziom zbiornika"}}};

        template <typename Enum>
        constexpr std::size_t COUNT_OF = std::to_underlying(Enum::count);

        // Menu entries are selected by index, so each list must match its enum.
        static_assert(LANGUAGE_TRANSLATIONS[0U].mainMenuItems.size() == COUNT_OF<MainMenuItem>);
        static_assert(LANGUAGE_TRANSLATIONS[0U].settingsMenuItems.size() == COUNT_OF<SettingsItem>);
        static_assert(
            LANGUAGE_TRANSLATIONS[0U].screensaverOptions.size() == COUNT_OF<configuration::settings::ScreensaverScreen>);
        static_assert(LANGUAGE_TRANSLATIONS[0U].homeScreenMenuItems.size() == COUNT_OF<configuration::settings::HomeScreen>);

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
                translations.tankLevelTitle,
                translations.setupTitle,
                translations.bluetoothCode,
                translations.bluetoothUnavailable,
                translations.retrying,
                translations.enterWifiInApp,
                translations.connectingWifi,
                translations.savingSettings,
                translations.wifiConnected,
                translations.invalidData,
                translations.invalidServer,
                translations.wrongPassword,
                translations.networkNotFound,
                translations.connectionFailed,
                translations.saveFailed,
                translations.claimTitle,
                translations.claimHint};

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

        static_assert(LANGUAGE_TRANSLATIONS.size() == COUNT_OF<configuration::settings::Language>);

        const LanguageTranslations &translationsFor(configuration::settings::Language language) noexcept
        {
            const auto index = static_cast<std::size_t>(std::to_underlying(language));
            return index < LANGUAGE_TRANSLATIONS.size()
                       ? LANGUAGE_TRANSLATIONS[index]
                       : LANGUAGE_TRANSLATIONS[0U];
        }

        const char *provisioningErrorText(
            connectivity::provisioning::ProvisioningError error,
            LanguageTranslations const &translations) noexcept
        {
            using Error = connectivity::provisioning::ProvisioningError;

            switch (error)
            {
            case Error::malformedCommand:
            case Error::unsupportedVersion:
            case Error::invalidSsid:
            case Error::invalidPassword:
                return translations.invalidData;
            case Error::invalidServerUrl:
                return translations.invalidServer;
            case Error::authenticationFailed:
                return translations.wrongPassword;
            case Error::accessPointNotFound:
                return translations.networkNotFound;
            case Error::connectionFailed:
                return translations.connectionFailed;
            case Error::storageFailure:
                return translations.saveFailed;
            case Error::none:
            case Error::busy:
            default:
                return nullptr;
            }
        }
    } // namespace

    display::interface::DisplayContent localizeScreen(
        display::interface::DisplayScreen screen, configuration::settings::Language language) noexcept
    {
        using display::interface::DisplayScreen;
        const auto &translations = translationsFor(language);
        display::interface::DisplayContent content{};

        switch (screen)
        {
        case DisplayScreen::error:
            content.title = translations.errorTitle;
            content.firstLine = translations.checkSystemStatus;
            break;
        case DisplayScreen::splash:
            content.title = PRODUCT_NAME;
            content.firstLine = translations.starting;
            break;
        case DisplayScreen::postSplash:
            content.title = PRODUCT_NAME;
            content.firstLine = translations.systemReady;
            break;
        case DisplayScreen::mainMenu:
            content.title = translations.mainMenuTitle;
            content.menuItems = translations.mainMenuItems;
            break;
        case DisplayScreen::sensors:
            content.title = translations.sensorsTitle;
            content.firstLine = translations.slaveReadings;
            content.secondLine = translations.noSensorData;
            break;
        case DisplayScreen::settings:
            content.title = translations.settingsTitle;
            content.menuItems = translations.settingsMenuItems;
            break;
        case DisplayScreen::screensaverSettings:
            content.title = translations.screensaverTitle;
            content.menuItems = translations.screensaverOptions;
            break;
        case DisplayScreen::languageSettings:
            content.title = translations.languageTitle;
            content.menuItems = LANGUAGE_NAMES;
            break;
        case DisplayScreen::homeScreenSettings:
            content.title = translations.homeScreenTitle;
            content.menuItems = translations.homeScreenMenuItems;
            break;
        case DisplayScreen::tankLevel:
            content.title = translations.tankLevelTitle;
            content.firstLine = translations.noSensorData;
            break;
        case DisplayScreen::firstConfiguration:
            content.title = PRODUCT_NAME;
            break;
        case DisplayScreen::deviceClaim:
            content.title = translations.claimTitle;
            content.firstLine = translations.claimHint;
            break;
        default:
            break;
        }

        return content;
    }

    display::interface::DisplayContent provisioningContent(
        connectivity::provisioning::ProvisioningPhase phase,
        connectivity::provisioning::ProvisioningError error,
        char const *passkey,
        configuration::settings::Language language) noexcept
    {
        using Phase = connectivity::provisioning::ProvisioningPhase;

        const auto &translations = translationsFor(language);
        display::interface::DisplayContent content{};
        content.title = translations.setupTitle;

        switch (phase)
        {
        case Phase::advertising:
            content.firstLine = translations.bluetoothCode;
            content.secondLine = passkey;
            break;
        case Phase::awaitingCredentials:
            content.firstLine = translations.enterWifiInApp;
            content.secondLine = provisioningErrorText(error, translations);
            break;
        case Phase::connecting:
            content.firstLine = translations.connectingWifi;
            break;
        case Phase::saving:
            content.firstLine = translations.savingSettings;
            break;
        case Phase::completed:
            content.firstLine = translations.wifiConnected;
            break;
        case Phase::unavailable:
        default:
            content.firstLine = translations.bluetoothUnavailable;
            content.secondLine = translations.retrying;
            break;
        }
        return content;
    }

    display::interface::DisplayContent deviceClaimContent(char const *claimCode, configuration::settings::Language language) noexcept
    {
        auto content = localizeScreen(display::interface::DisplayScreen::deviceClaim, language);
        content.secondLine = claimCode;
        return content;
    }

    std::uint8_t menuItemCount(display::interface::DisplayScreen screen) noexcept
    {
        // Every language has the same number of entries.
        return static_cast<std::uint8_t>(localizeScreen(screen, configuration::settings::Language::english).menuItems.size());
    }
} // namespace human_machine_interface::presentation
