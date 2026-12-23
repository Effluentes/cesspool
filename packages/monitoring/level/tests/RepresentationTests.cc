#include <catch2/catch_test_macros.hpp>

#include <monitoring/level/Level.hh>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>
#include <version>

#if defined(__cpp_impl_reflection) && __has_include(<meta>)
#include <meta>
#endif

namespace
{
    TEST_CASE("Local object lifetime is separate from frame decoding", "[telemetry][cpp26]")
    {
        constexpr std::uint32_t value{0x12345678U};
        // Native representation only. Never treat a radio buffer as a Reading.
        alignas(std::uint32_t) auto storage = std::bit_cast<std::array<std::byte, sizeof(value)>>(value);
#ifdef __cpp_lib_start_lifetime_as
        auto const *local = std::start_lifetime_as<std::uint32_t>(storage.data());
        CHECK(*local == value);
#else
        CHECK(std::bit_cast<std::uint32_t>(storage) == value);
#endif
    }

#if defined(__cpp_impl_reflection) && __has_include(<meta>)
    // Reflect only this public projection. No domain or configuration object is traversed.
    struct PublicDecision
    {
        monitoring::level::Quality quality;
        bool alarm;
    };

    consteval bool fieldsMatchAllowlist()
    {
        constexpr std::array<std::string_view, 2U> names{"quality", "alarm"};
        auto const fields = std::meta::nonstatic_data_members_of(^^PublicDecision, std::meta::access_context::current());
        if (fields.size() != names.size())
        {
            return false;
        }
        for (std::size_t i = 0U; i < names.size(); ++i)
        {
            if (std::meta::identifier_of(fields[i]) != names[i])
            {
                return false;
            }
        }
        return true;
    }
    static_assert(fieldsMatchAllowlist());
#endif
} // namespace
