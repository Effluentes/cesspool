#include <esp32/device/BootHealth.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include <esp_app_desc.h>
#include <esp_crt_bundle.h>
#include <esp_http_client.h>
#include <esp_image_format.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <psa/crypto.h>

namespace esp32::device
{
    namespace
    {
        constexpr std::string_view URL = CESSPOOL_OTA_URL;
        static_assert(URL.starts_with("https://") && URL.size() <= 255U);
        constexpr std::array<std::uint8_t, 32U> SIGNED_IMAGE_SHA256{CESSPOOL_OTA_DIGEST};
        constexpr int NETWORK_TIMEOUT_MS = 10'000;
        constexpr TickType_t DOWNLOAD_WINDOW = pdMS_TO_TICKS(120'000U);

        [[nodiscard]] bool streamImage(
            esp_http_client_handle_t client,
            esp_ota_handle_t handle,
            std::size_t remaining,
            psa_hash_operation_t &hash) noexcept
        {
            const auto start = xTaskGetTickCount();
            std::array<std::uint8_t, 1024U> buffer{};
            while (remaining != 0U)
            {
                const auto length = std::min(remaining, buffer.size());
                const int count = esp_http_client_read(
                    client, reinterpret_cast<char *>(buffer.data()), static_cast<int>(length));
                if (count <= 0 || xTaskGetTickCount() - start >= DOWNLOAD_WINDOW)
                {
                    return false;
                }
                const auto bytes = static_cast<std::size_t>(count);
                if (psa_hash_update(&hash, buffer.data(), bytes) != PSA_SUCCESS ||
                    esp_ota_write(handle, buffer.data(), bytes) != ESP_OK)
                {
                    return false;
                }
                remaining -= bytes;
            }
            return esp_http_client_is_complete_data_received(client) &&
                   psa_hash_verify(&hash, SIGNED_IMAGE_SHA256.data(), SIGNED_IMAGE_SHA256.size()) ==
                       PSA_SUCCESS;
        }

        [[nodiscard]] bool stageImage(esp_http_client_handle_t client, esp_partition_t const *target) noexcept
        {
            if (esp_http_client_get_transport_type(client) != HTTP_TRANSPORT_OVER_SSL ||
                esp_http_client_open(client, 0) != ESP_OK)
            {
                return false;
            }
            const auto length = esp_http_client_fetch_headers(client);
            if (esp_http_client_get_status_code(client) != HttpStatus_Ok ||
                esp_http_client_is_chunked_response(client) || length <= 0 || length > target->size)
            {
                return false;
            }

            esp_ota_handle_t handle{};
            if (psa_crypto_init() != PSA_SUCCESS ||
                esp_ota_begin(target, OTA_WITH_SEQUENTIAL_WRITES, &handle) != ESP_OK)
            {
                return false;
            }
            auto hash = psa_hash_operation_init();
            const bool complete = psa_hash_setup(&hash, PSA_ALG_SHA_256) == PSA_SUCCESS &&
                                  streamImage(client, handle, static_cast<std::size_t>(length), hash);
            (void)psa_hash_abort(&hash);
            if (!complete)
            {
                (void)esp_ota_abort(handle);
                return false;
            }
            // IDF verifies the image signature and consumes the handle, including on failure.
            return esp_ota_end(handle) == ESP_OK;
        }

        [[nodiscard]] bool isDifferentBuildOfSameProject(esp_partition_t const *target) noexcept
        {
            esp_app_desc_t candidate{};
            auto const *current = esp_app_get_description();
            return esp_ota_get_partition_description(target, &candidate) == ESP_OK &&
                   std::ranges::equal(candidate.project_name, current->project_name) &&
                   !std::ranges::equal(candidate.app_elf_sha256, current->app_elf_sha256);
        }
    } // namespace

    void BootHealth::installBenchImage() const noexcept
    {
        auto const *running = esp_ota_get_running_partition();
        if (running == nullptr || running != esp_ota_get_boot_partition())
        {
            logger_.error("BENCH OTA running slot no longer selected");
            return;
        }
        auto const *target = esp_ota_get_next_update_partition(running);
        if (target == nullptr || target == running)
        {
            logger_.error("BENCH OTA no safe inactive slot");
            return;
        }

        // A serial-flashed app can have VALID metadata without a verified signature.
        const esp_partition_pos_t fallback{.offset = running->address, .size = running->size};
        esp_image_metadata_t metadata{};
        if (esp_image_verify(ESP_IMAGE_VERIFY, &fallback, &metadata) != ESP_OK)
        {
            logger_.error("BENCH OTA fallback image failed verification");
            return;
        }

        esp_http_client_config_t config{};
        config.url = URL.data();
        config.method = HTTP_METHOD_GET;
        config.transport_type = HTTP_TRANSPORT_OVER_SSL;
        config.crt_bundle_attach = esp_crt_bundle_attach;
        config.disable_auto_redirect = true;
        config.timeout_ms = NETWORK_TIMEOUT_MS;
        auto *client = esp_http_client_init(&config);
        if (client == nullptr)
        {
            logger_.error("BENCH OTA HTTPS initialization failed");
            return;
        }
        logger_.info("BENCH OTA downloading pinned image");
        const bool staged = stageImage(client, target);
        (void)esp_http_client_cleanup(client);

        if (!staged || !isDifferentBuildOfSameProject(target) || fault_.load() ||
            running != esp_ota_get_boot_partition() || esp_ota_set_boot_partition(target) != ESP_OK)
        {
            logger_.error("BENCH OTA download, verification or selection failed");
            return;
        }
        logger_.info("BENCH OTA signed image selected; restarting");
        esp_restart();
    }
} // namespace esp32::device
