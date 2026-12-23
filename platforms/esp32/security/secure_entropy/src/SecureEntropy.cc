#include <esp32/security/SecureEntropy.hh>

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include <bootloader_random.h>
#include <esp_random.h>
#include <psa/crypto.h>

namespace esp32::security
{
    void SecureEntropy::init() noexcept
    {
        bootloader_random_enable();
        esp_fill_random(seed_.data(), seed_.size());
        bootloader_random_disable();

        // A predictable passkey is worse than no boot at all.
        if (psa_crypto_init() != PSA_SUCCESS)
        {
            std::abort();
        }
        seeded_ = true;
    }

    std::uint32_t SecureEntropy::next() noexcept
    {
        constexpr std::size_t DIGEST_SIZE = 32U;

        const std::array<std::uint32_t, 2U> suffix{
            counter_.fetch_add(1U, std::memory_order_relaxed), esp_random()};
        std::array<std::uint8_t, SEED_SIZE + sizeof(suffix)> input{};
        std::copy(seed_.begin(), seed_.end(), input.begin());
        std::memcpy(input.data() + SEED_SIZE, suffix.data(), sizeof(suffix));

        std::array<std::uint8_t, DIGEST_SIZE> digest{};
        std::size_t digestLength = 0U;
        if (!seeded_ ||
            psa_hash_compute(
                PSA_ALG_SHA_256, input.data(), input.size(), digest.data(), digest.size(), &digestLength) !=
                PSA_SUCCESS)
        {
            std::abort();
        }

        std::uint32_t value = 0U;
        std::memcpy(&value, digest.data(), sizeof(value));
        return value;
    }
} // namespace esp32::security
