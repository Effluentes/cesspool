#pragma once

#include <monitoring/radio/interface/Authenticator.hh>

#include <span>

#include <psa/crypto.h>

namespace esp32::security
{
    // Borrows the PSA HMAC key of one device pair. Creating, owning and destroying the key stay
    // with provisioning. There is deliberately no fallback to device identifiers or demo keys.
    class RadioAuthenticator final : public ::monitoring::radio::interface::Authenticator
    {
    public:
        explicit RadioAuthenticator(mbedtls_svc_key_id_t key) noexcept : key_(key) {}

        [[nodiscard]] bool sign(
            ::monitoring::radio::Bytes data,
            std::span<::monitoring::radio::Byte, ::monitoring::radio::TAG_SIZE> tag) const noexcept override;

        [[nodiscard]] bool verify(
            ::monitoring::radio::Bytes data,
            std::span<::monitoring::radio::Byte const, ::monitoring::radio::TAG_SIZE> tag)
            const noexcept override;

    private:
        mbedtls_svc_key_id_t key_;
    };
} // namespace esp32::security
