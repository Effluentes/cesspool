#pragma once

#include <array>
#include <cstddef>

namespace foundation::core
{
    // Compile-time check, for example that no pin is used twice.
    template <typename T, std::size_t N>
    [[nodiscard]] consteval bool allDistinct(std::array<T, N> const &values) noexcept
    {
        for (std::size_t i = 0U; i < N; ++i)
        {
            for (std::size_t j = 0U; j < i; ++j)
            {
                if (values[i] == values[j])
                {
                    return false;
                }
            }
        }
        return true;
    }
} // namespace foundation::core
