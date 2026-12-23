#pragma once

#include <device/identity/DeviceCredential.hh>
#include <security/entropy/interface/EntropySource.hh>

#include <cstddef>
#include <cstdint>

namespace device::identity
{
    // 256 random bits; every server gets its own credential.
    [[nodiscard]] inline DeviceCredential generateDeviceCredential(
        security::entropy::interface::EntropySource &entropy) noexcept
    {
        DeviceCredential credential{};
        std::uint32_t word = 0U;
        for (std::size_t index = 0U; index < credential.bytes.size(); ++index)
        {
            const auto shift = 8U * (index % sizeof(word));
            if (shift == 0U)
            {
                word = entropy.next();
            }
            credential.bytes[index] = static_cast<std::uint8_t>((word >> shift) & 0xFFU);
        }
        return credential;
    }
} // namespace device::identity
