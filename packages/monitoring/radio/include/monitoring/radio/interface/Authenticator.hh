#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace monitoring::radio
{
    using Byte = std::uint8_t;
    using Bytes = std::span<Byte const>;
    inline constexpr std::size_t TAG_SIZE = 16U;
} // namespace monitoring::radio

namespace monitoring::radio::interface
{
    // Message authentication with one provisioned HMAC-SHA-256 key per pair of devices.
    class Authenticator
    {
    public:
        virtual ~Authenticator() = default;

        [[nodiscard]] virtual bool sign(Bytes data, std::span<Byte, TAG_SIZE> tag) const noexcept = 0;
        [[nodiscard]] virtual bool verify(Bytes data, std::span<Byte const, TAG_SIZE> tag) const noexcept = 0;
    };
} // namespace monitoring::radio::interface
