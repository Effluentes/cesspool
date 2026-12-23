#include <esp32/security/RadioAuthenticator.hh>

#include <cstddef>

namespace esp32::security
{
    namespace
    {
        using ::monitoring::radio::Byte;
        using ::monitoring::radio::Bytes;
        using ::monitoring::radio::TAG_SIZE;

        constexpr psa_algorithm_t MAC =
            PSA_ALG_TRUNCATED_MAC(PSA_ALG_HMAC(PSA_ALG_SHA_256), TAG_SIZE);
    } // namespace

    bool RadioAuthenticator::sign(Bytes data, std::span<Byte, TAG_SIZE> tag) const noexcept
    {
        std::size_t length = 0U;
        const auto status =
            psa_mac_compute(key_, MAC, data.data(), data.size(), tag.data(), tag.size(), &length);
        return status == PSA_SUCCESS && length == tag.size();
    }

    bool RadioAuthenticator::verify(Bytes data, std::span<Byte const, TAG_SIZE> tag) const noexcept
    {
        return psa_mac_verify(key_, MAC, data.data(), data.size(), tag.data(), tag.size()) == PSA_SUCCESS;
    }
} // namespace esp32::security
