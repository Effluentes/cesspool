#pragma once

#include <cstdint>

namespace connectivity::interface
{
    // Implementations must be backed by a cryptographically secure generator:
    // pairing passkeys are derived from it.
    class EntropySource
    {
    public:
        virtual ~EntropySource() = default;

        [[nodiscard]] virtual std::uint32_t next() noexcept = 0;
    };
} // namespace connectivity::interface
