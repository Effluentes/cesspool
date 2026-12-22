#include <esp32/configuration/configuration/ConfigurationStore/ConfigurationStore.hh>

#include <esp_err.h>
#include <nvs.h>
#include <nvs_flash.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>
#include <vector>

namespace esp32::configuration
{
    namespace detail
    {
        inline constexpr char NVS_NAMESPACE[] = "config";
        inline constexpr char WIFI_CONFIGURATION_KEY[] = "wifi";
        inline constexpr char LANGUAGE_CONFIGURATION_KEY[] = "language";
        inline constexpr char SCREENSAVER_CONFIGURATION_KEY[] = "screensaver";
        inline constexpr char HOME_SCREEN_CONFIGURATION_KEY[] = "home-screen";
        inline constexpr std::uint32_t WIFI_CONFIGURATION_VERSION = 4U;
        inline constexpr std::size_t MAX_WIFI_SSID_LENGTH = 32U;
        inline constexpr std::size_t MAX_WIFI_PASSWORD_LENGTH = 64U;

        struct StoredWifiConfigurationHeader
        {
            std::uint32_t version;
            std::uint16_t ssidLength;
            std::uint16_t passwordLength;
        };

        static_assert(std::is_trivially_copyable_v<StoredWifiConfigurationHeader>);

        esp_err_t initializeNvs() noexcept
        {
            static const esp_err_t result = []() noexcept
            {
                auto initResult = nvs_flash_init();
                if (initResult != ESP_ERR_NVS_NO_FREE_PAGES &&
                    initResult != ESP_ERR_NVS_NEW_VERSION_FOUND)
                {
                    return initResult;
                }

                const auto eraseResult = nvs_flash_erase();
                if (eraseResult != ESP_OK)
                {
                    return eraseResult;
                }

                std::printf("[ConfigurationStore] NVS data erased to recover from initialization error\n");
                initResult = nvs_flash_init();
                return initResult;
            }();
            return result;
        }

        class NvsHandle final
        {
        public:
            NvsHandle() noexcept = default;
            ~NvsHandle() noexcept
            {
                if (isOpen_)
                {
                    nvs_close(handle_);
                }
            }

            NvsHandle(NvsHandle const &) = delete;
            NvsHandle &operator=(NvsHandle const &) = delete;

            esp_err_t open(char const *namespaceName, nvs_open_mode_t mode) noexcept
            {
                if (isOpen_)
                {
                    return ESP_ERR_INVALID_STATE;
                }

                nvs_handle_t rawHandle{};
                const auto result = nvs_open(namespaceName, mode, &rawHandle);
                if (result == ESP_OK)
                {
                    handle_ = rawHandle;
                    isOpen_ = true;
                }
                return result;
            }

            [[nodiscard]] nvs_handle_t get() const noexcept { return handle_; }

        private:
            nvs_handle_t handle_{};
            bool isOpen_{false};
        };
    } // namespace detail

    namespace
    {
        struct NvsOpenResult
        {
            esp_err_t status;
            bool initializationFailed;
        };

        NvsOpenResult openConfigurationNamespace(nvs_open_mode_t mode, detail::NvsHandle &handle) noexcept
        {
            const auto initResult = detail::initializeNvs();
            if (initResult != ESP_OK)
            {
                return {initResult, true};
            }

            return {handle.open(detail::NVS_NAMESPACE, mode), false};
        }

        std::expected<void, ::configuration::interface::ConfigReaderError>
        checkNvsReadResult(esp_err_t result) noexcept
        {
            using Error = ::configuration::interface::ConfigReaderError;

            if (result == ESP_OK)
            {
                return {};
            }
            if (result == ESP_ERR_NVS_NOT_FOUND)
            {
                return std::unexpected(Error::CONFIGURATION_NOT_FOUND);
            }
            if (result == ESP_ERR_NVS_INVALID_LENGTH || result == ESP_ERR_NVS_TYPE_MISMATCH)
            {
                return std::unexpected(Error::INVALID_FORMAT);
            }
            return std::unexpected(Error::STORAGE_ERROR);
        }
    } // namespace

    std::expected<::configuration::Configuration, ::configuration::interface::ConfigReaderError>
    ConfigurationStore::readConfiguration()
    {
        using Error = ::configuration::interface::ConfigReaderError;
        detail::NvsHandle handle{};
        const auto openResult = openConfigurationNamespace(NVS_READONLY, handle);
        if (!openResult.initializationFailed && openResult.status == ESP_ERR_NVS_NOT_FOUND)
        {
            return std::unexpected(Error::CONFIGURATION_NOT_FOUND);
        }
        if (openResult.status != ESP_OK)
        {
            return std::unexpected(Error::STORAGE_ERROR);
        }
        std::size_t storedSize = 0U;
        auto readResult = nvs_get_blob(handle.get(), detail::WIFI_CONFIGURATION_KEY, nullptr, &storedSize);
        if (auto result = checkNvsReadResult(readResult); !result)
        {
            return std::unexpected(result.error());
        }

        if (storedSize < sizeof(detail::StoredWifiConfigurationHeader))
        {
            return std::unexpected(Error::INVALID_FORMAT);
        }

        std::vector<char> storedData(storedSize);
        auto actualSize = storedSize;
        readResult = nvs_get_blob(handle.get(), detail::WIFI_CONFIGURATION_KEY, storedData.data(), &actualSize);
        if (auto result = checkNvsReadResult(readResult); !result)
        {
            return std::unexpected(result.error());
        }
        if (actualSize != storedSize)
        {
            return std::unexpected(Error::INVALID_FORMAT);
        }

        detail::StoredWifiConfigurationHeader stored{};
        std::memcpy(&stored, storedData.data(), sizeof(stored));
        const auto payloadSize = storedSize - sizeof(stored);
        if (stored.version != detail::WIFI_CONFIGURATION_VERSION ||
            stored.ssidLength > detail::MAX_WIFI_SSID_LENGTH ||
            stored.passwordLength > detail::MAX_WIFI_PASSWORD_LENGTH ||
            stored.ssidLength > payloadSize ||
            stored.passwordLength != payloadSize - stored.ssidLength)
        {
            return std::unexpected(Error::INVALID_FORMAT);
        }

        std::uint8_t storedLanguage{};
        const auto languageResult = nvs_get_u8(
            handle.get(),
            detail::LANGUAGE_CONFIGURATION_KEY,
            &storedLanguage);
        auto language = ::configuration::Language::english;
        if (languageResult == ESP_OK)
        {
            if (storedLanguage >= static_cast<std::uint8_t>(::configuration::Language::count))
            {
                return std::unexpected(Error::INVALID_FORMAT);
            }
            language = static_cast<::configuration::Language>(storedLanguage);
        }
        else if (languageResult != ESP_ERR_NVS_NOT_FOUND)
        {
            return std::unexpected(languageResult == ESP_ERR_NVS_TYPE_MISMATCH
                                       ? Error::INVALID_FORMAT
                                       : Error::STORAGE_ERROR);
        }

        std::uint8_t storedScreensaver{};
        const auto screensaverResult = nvs_get_u8(
            handle.get(),
            detail::SCREENSAVER_CONFIGURATION_KEY,
            &storedScreensaver);
        auto screensaverScreen = ::configuration::ScreensaverScreen::disabled;
        if (screensaverResult == ESP_OK)
        {
            if (storedScreensaver >=
                static_cast<std::uint8_t>(::configuration::ScreensaverScreen::count))
            {
                return std::unexpected(Error::INVALID_FORMAT);
            }
            screensaverScreen = static_cast<::configuration::ScreensaverScreen>(storedScreensaver);
        }
        else if (screensaverResult != ESP_ERR_NVS_NOT_FOUND)
        {
            return std::unexpected(screensaverResult == ESP_ERR_NVS_TYPE_MISMATCH
                                       ? Error::INVALID_FORMAT
                                       : Error::STORAGE_ERROR);
        }

        std::uint8_t storedHomeScreen{};
        const auto homeScreenResult = nvs_get_u8(
            handle.get(),
            detail::HOME_SCREEN_CONFIGURATION_KEY,
            &storedHomeScreen);
        auto homeScreen = ::configuration::HomeScreen::tank_level;
        if (homeScreenResult == ESP_OK)
        {
            if (storedHomeScreen >=
                static_cast<std::uint8_t>(::configuration::HomeScreen::count))
            {
                return std::unexpected(Error::INVALID_FORMAT);
            }
            homeScreen = static_cast<::configuration::HomeScreen>(storedHomeScreen);
        }
        else if (homeScreenResult != ESP_ERR_NVS_NOT_FOUND)
        {
            return std::unexpected(homeScreenResult == ESP_ERR_NVS_TYPE_MISMATCH
                                       ? Error::INVALID_FORMAT
                                       : Error::STORAGE_ERROR);
        }

        const auto *const credentials = storedData.data() + sizeof(stored);
        ::configuration::Configuration configuration{};
        configuration.language = language;
        configuration.screensaverScreen = screensaverScreen;
        configuration.homeScreen = homeScreen;
        configuration.wifi.ssid.assign(credentials, stored.ssidLength);
        configuration.wifi.password.assign(credentials + stored.ssidLength, stored.passwordLength);

        return configuration;
    }

    std::expected<void, ::configuration::interface::ConfigWriterError> ConfigurationStore::writeConfiguration(
        ::configuration::Configuration const &configuration)
    {
        using Error = ::configuration::interface::ConfigWriterError;
        using detail::StoredWifiConfigurationHeader;

        const auto &ssid = configuration.wifi.ssid;
        const auto &password = configuration.wifi.password;

        constexpr auto headerSize = sizeof(StoredWifiConfigurationHeader);
        if (ssid.size() > detail::MAX_WIFI_SSID_LENGTH ||
            password.size() > detail::MAX_WIFI_PASSWORD_LENGTH ||
            static_cast<std::uint8_t>(configuration.homeScreen) >=
                static_cast<std::uint8_t>(::configuration::HomeScreen::count))
        {
            return std::unexpected(Error::STORAGE_ERROR);
        }

        StoredWifiConfigurationHeader stored{
            detail::WIFI_CONFIGURATION_VERSION,
            static_cast<std::uint16_t>(ssid.size()),
            static_cast<std::uint16_t>(password.size())};
        std::vector<char> storedData(headerSize + ssid.size() + password.size());
        std::memcpy(storedData.data(), &stored, headerSize);
        auto *const credentials = storedData.data() + headerSize;
        std::copy(ssid.begin(), ssid.end(), credentials);
        std::copy(password.begin(), password.end(), credentials + ssid.size());

        detail::NvsHandle handle{};
        if (openConfigurationNamespace(NVS_READWRITE, handle).status != ESP_OK)
        {
            return std::unexpected(Error::STORAGE_ERROR);
        }

        if (nvs_set_blob(handle.get(), detail::WIFI_CONFIGURATION_KEY, storedData.data(), storedData.size()) != ESP_OK ||
            nvs_set_u8(
                handle.get(),
                detail::LANGUAGE_CONFIGURATION_KEY,
                static_cast<std::uint8_t>(configuration.language)) != ESP_OK ||
            nvs_set_u8(
                handle.get(),
                detail::SCREENSAVER_CONFIGURATION_KEY,
                static_cast<std::uint8_t>(configuration.screensaverScreen)) != ESP_OK ||
            nvs_set_u8(
                handle.get(),
                detail::HOME_SCREEN_CONFIGURATION_KEY,
                static_cast<std::uint8_t>(configuration.homeScreen)) != ESP_OK ||
            nvs_commit(handle.get()) != ESP_OK)
        {
            return std::unexpected(Error::STORAGE_ERROR);
        }

        return {};
    }
} // namespace esp32::configuration
