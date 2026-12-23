#pragma once

#include <connectivity/provisioning/interface/EntropySource.hh>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace esp32::security
{
    // esp_random() is only guaranteed to be truly random while a radio is running, but
    // passkeys are needed before that. A 256-bit seed is therefore taken at boot from the
    // SAR ADC noise source, and output is SHA-256(seed, counter, esp_random()).
    class SecureEntropy final : public ::connectivity::interface::EntropySource
    {
    public:
        // Must run once, before Wi-Fi, Bluetooth, ADC or I2S is used.
        void init() noexcept;

        // Thread-safe.
        [[nodiscard]] std::uint32_t next() noexcept override;

    private:
        static constexpr std::size_t SEED_SIZE = 32U;

        std::array<std::uint8_t, SEED_SIZE> seed_{};
        std::atomic<std::uint32_t> counter_{0U};
        bool seeded_{false};
    };
} // namespace esp32::security
