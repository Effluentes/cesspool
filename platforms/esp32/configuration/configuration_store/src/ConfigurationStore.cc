#include <esp32/configuration/ConfigurationStore.hh>

#include <configuration/settings/ConfigurationCodec.hh>

#include <array>
#include <cstddef>
#include <span>

#include <esp_err.h>
#include <nvs.h>
#include <nvs_flash.h>

namespace esp32::configuration
{
    namespace detail
    {
        inline constexpr char NVS_NAMESPACE[] = "config";
        inline constexpr char CONFIGURATION_BLOB_KEY[] = "cfg_blob";

        esp_err_t initializeNvs(::observability::logs::Logger const &logger) noexcept
        {
            static bool initialized = false;
            if (initialized)
            {
                return ESP_OK;
            }

            auto initResult = nvs_flash_init();
            if (initResult == ESP_ERR_NVS_NO_FREE_PAGES ||
                initResult == ESP_ERR_NVS_NEW_VERSION_FOUND)
            {
                const auto eraseResult = nvs_flash_erase();
                if (eraseResult != ESP_OK)
                {
                    return eraseResult;
                }

                logger.warn("NVS data erased to recover from initialization error");
                initResult = nvs_flash_init();
            }

            if (initResult == ESP_OK)
            {
                initialized = true;
            }
            return initResult;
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

        NvsOpenResult openConfigurationNamespace(
            nvs_open_mode_t mode,
            detail::NvsHandle &handle,
            ::observability::logs::Logger const &logger) noexcept
        {
            const auto initResult = detail::initializeNvs(logger);
            if (initResult != ESP_OK)
            {
                return {initResult, true};
            }

            return {handle.open(detail::NVS_NAMESPACE, mode), false};
        }

        std::expected<void, ::configuration::settings::interface::ConfigReaderError>
        checkNvsReadResult(esp_err_t result) noexcept
        {
            using Error = ::configuration::settings::interface::ConfigReaderError;

            if (result == ESP_OK)
            {
                return {};
            }
            if (result == ESP_ERR_NVS_NOT_FOUND)
            {
                return std::unexpected(Error::configurationNotFound);
            }
            if (result == ESP_ERR_NVS_INVALID_LENGTH || result == ESP_ERR_NVS_TYPE_MISMATCH)
            {
                return std::unexpected(Error::invalidFormat);
            }
            return std::unexpected(Error::storageError);
        }
    } // namespace

    std::expected<::configuration::settings::Configuration, ::configuration::settings::interface::ConfigReaderError>
    ConfigurationStore::readConfiguration()
    {
        using Error = ::configuration::settings::interface::ConfigReaderError;
        using ::configuration::settings::codec::PersistedConfigurationBlob;

        detail::NvsHandle handle{};
        const auto openResult = openConfigurationNamespace(NVS_READONLY, handle, logger_);
        if (!openResult.initializationFailed && openResult.status == ESP_ERR_NVS_NOT_FOUND)
        {
            return std::unexpected(Error::configurationNotFound);
        }
        if (openResult.status != ESP_OK)
        {
            return std::unexpected(Error::storageError);
        }

        // Records written by older firmware are shorter; the codec recognizes them by size.
        std::array<std::byte, sizeof(PersistedConfigurationBlob)> blob{};
        std::size_t blobSize = blob.size();
        const auto readResult = nvs_get_blob(
            handle.get(),
            detail::CONFIGURATION_BLOB_KEY,
            blob.data(),
            &blobSize);
        if (auto result = checkNvsReadResult(readResult); !result)
        {
            return std::unexpected(result.error());
        }

        return ::configuration::settings::codec::decode(std::span<std::byte const>{blob}.first(blobSize));
    }

    std::expected<void, ::configuration::settings::interface::ConfigWriterError>
    ConfigurationStore::writeConfiguration(::configuration::settings::Configuration const &configuration)
    {
        using Error = ::configuration::settings::interface::ConfigWriterError;

        const auto encoded = ::configuration::settings::codec::encode(configuration);
        if (!encoded.has_value())
        {
            return std::unexpected(encoded.error());
        }

        detail::NvsHandle handle{};
        if (openConfigurationNamespace(NVS_READWRITE, handle, logger_).status != ESP_OK)
        {
            return std::unexpected(Error::storageError);
        }

        const auto &blob = encoded.value();
        if (nvs_set_blob(handle.get(), detail::CONFIGURATION_BLOB_KEY, &blob, sizeof(blob)) != ESP_OK ||
            nvs_commit(handle.get()) != ESP_OK)
        {
            return std::unexpected(Error::storageError);
        }

        return {};
    }

    std::expected<void, ::configuration::settings::interface::ConfigWriterError>
    ConfigurationStore::eraseConfiguration()
    {
        using Error = ::configuration::settings::interface::ConfigWriterError;

        detail::NvsHandle handle{};
        const auto openResult = openConfigurationNamespace(NVS_READWRITE, handle, logger_);
        if (!openResult.initializationFailed && openResult.status == ESP_ERR_NVS_NOT_FOUND)
        {
            return {};
        }
        if (openResult.status != ESP_OK)
        {
            return std::unexpected(Error::storageError);
        }

        const auto eraseResult = nvs_erase_key(handle.get(), detail::CONFIGURATION_BLOB_KEY);
        if (eraseResult != ESP_OK && eraseResult != ESP_ERR_NVS_NOT_FOUND)
        {
            return std::unexpected(Error::storageError);
        }

        if (eraseResult == ESP_OK && nvs_commit(handle.get()) != ESP_OK)
        {
            return std::unexpected(Error::storageError);
        }

        return {};
    }
} // namespace esp32::configuration
