#pragma once

#include <cstdint>
#include <version>

namespace foundation::core
{
    // Report library support separately for the host and the firmware compiler.
    struct LibraryFeatures
    {
        std::uint32_t expected{};
        std::uint32_t mdspan{};
        std::uint32_t inplaceVector{};
        std::uint32_t startLifetime{};
        std::uint32_t reflection{};
    };

    inline constinit LibraryFeatures const LIBRARY_FEATURES = []
    {
        LibraryFeatures result{};
#ifdef __cpp_lib_expected
        result.expected = __cpp_lib_expected;
#endif
#ifdef __cpp_lib_mdspan
        result.mdspan = __cpp_lib_mdspan;
#endif
#ifdef __cpp_lib_inplace_vector
        result.inplaceVector = __cpp_lib_inplace_vector;
#endif
#ifdef __cpp_lib_start_lifetime_as
        result.startLifetime = __cpp_lib_start_lifetime_as;
#endif
#ifdef __cpp_impl_reflection
        result.reflection = __cpp_impl_reflection;
#endif
        return result;
    }();
} // namespace foundation::core
