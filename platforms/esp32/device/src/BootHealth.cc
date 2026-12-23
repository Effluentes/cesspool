#include <esp32/device/BootHealth.hh>

#include <array>
#include <cstddef>
#include <optional>

#include <esp_ota_ops.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

namespace esp32::device
{
    namespace
    {
#ifdef CESSPOOL_BENCH_OTA
        constexpr std::size_t STACK_BYTES = 12'288U; // TLS handshake and signature verification.
        constexpr bool BENCH_ENABLED = true;
#else
        constexpr std::size_t STACK_BYTES = 6'144U;
        constexpr bool BENCH_ENABLED = false;
#endif
        constexpr UBaseType_t WORKER_PRIORITY = 2U;
        constexpr TickType_t STARTUP_WINDOW = pdMS_TO_TICKS(10'000U);

        // IDF's mark APIs modify the selected entry, not necessarily the running slot.
        [[nodiscard]] std::optional<esp_ota_img_states_t> selectedRunningState() noexcept
        {
            auto const *running = esp_ota_get_running_partition();
            esp_ota_img_states_t state{};
            if (running == nullptr || running != esp_ota_get_boot_partition() ||
                esp_ota_get_state_partition(running, &state) != ESP_OK)
            {
                return std::nullopt;
            }
            return state;
        }
    } // namespace

    void BootHealth::start() noexcept
    {
        const auto state = selectedRunningState();
        if (!state.has_value())
        {
            logger_.error("OTA state unavailable or running slot differs from selection");
            return;
        }
        pending_ = *state == ESP_OTA_IMG_PENDING_VERIFY;
        if (!pending_ && !(BENCH_ENABLED && *state == ESP_OTA_IMG_VALID))
        {
            return;
        }
        if (pending_)
        {
            logger_.info("OTA pending local startup verification");
        }

        static StaticTask_t control{};
        static std::array<StackType_t, STACK_BYTES> stack{};
        if (xTaskCreateStatic(
                &workerEntry, "boot_health", stack.size(), this, WORKER_PRIORITY, stack.data(), &control) ==
            nullptr)
        {
            logger_.error("OTA worker unavailable");
            rejectPending();
        }
    }

    void BootHealth::workerEntry(void *context)
    {
        vTaskDelay(STARTUP_WINDOW);
        static_cast<BootHealth *>(context)->checkStartup();
        vTaskDelete(nullptr);
    }

    void BootHealth::rejectPending() const noexcept
    {
        if (pending_ && selectedRunningState() == ESP_OTA_IMG_PENDING_VERIFY)
        {
            // IDF checks for a bootable fallback before invalidating this image.
            logger_.error("OTA rejecting pending image");
            const auto result = esp_ota_mark_app_invalid_rollback_and_reboot();
            logger_.fatal("OTA rollback unavailable (err={})", static_cast<std::int32_t>(result));
        }
    }

    void BootHealth::checkStartup() const noexcept
    {
        if (!inputReady_.load() || !homeReady_.load() || fault_.load())
        {
            logger_.error("OTA local startup check failed");
            rejectPending();
            return;
        }
        if (pending_)
        {
            if (selectedRunningState() == ESP_OTA_IMG_PENDING_VERIFY &&
                esp_ota_mark_app_valid_cancel_rollback() == ESP_OK &&
                selectedRunningState() == ESP_OTA_IMG_VALID)
            {
                logger_.info("OTA image confirmed by local startup");
                return;
            }
            logger_.error("OTA confirmation failed");
            rejectPending();
            return;
        }
#ifdef CESSPOOL_BENCH_OTA
        const auto baseline = backPresses_.load();
        logger_.warn("BENCH OTA armed: press BACK three times within 60 seconds");
        const auto start = xTaskGetTickCount();
        while (xTaskGetTickCount() - start < pdMS_TO_TICKS(60'000U) && !fault_.load())
        {
            if (backPresses_.load() - baseline >= 3U)
            {
                if (selectedRunningState() == ESP_OTA_IMG_VALID)
                {
                    installBenchImage();
                }
                return;
            }
            vTaskDelay(pdMS_TO_TICKS(100U));
        }
        logger_.info("BENCH OTA disarmed");
#endif
    }
} // namespace esp32::device
