#pragma once

#include <cstdint>

namespace security::entropy::interface
{
    // Implementations must be backed by a cryptographically secure generator: pairing passkeys
    // and device credentials are derived from it. Callable from any task.
    class EntropySource
    {
    public:
        virtual ~EntropySource() = default;

        [[nodiscard]] virtual std::uint32_t next() noexcept = 0;
    };
} // namespace security::entropy::interface
