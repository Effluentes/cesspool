#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <string_view>
#include <type_traits>

namespace foundation::core
{
    // Text of limited length without heap memory. Not null-terminated when full.
    template <std::size_t Capacity>
    class FixedString final
    {
    public:
        constexpr FixedString() noexcept = default;

        constexpr bool assign(std::string_view value) noexcept
        {
            if (value.size() > Capacity)
            {
                return false;
            }

            data_.fill('\0');
            std::copy(value.begin(), value.end(), data_.begin());
            length_ = value.size();
            return true;
        }

        constexpr void clear() noexcept
        {
            data_.fill('\0');
            length_ = 0U;
        }

        [[nodiscard]] constexpr bool empty() const noexcept
        {
            return length_ == 0U;
        }

        [[nodiscard]] constexpr std::size_t size() const noexcept
        {
            return length_;
        }

        [[nodiscard]] static constexpr std::size_t capacity() noexcept
        {
            return Capacity;
        }

        [[nodiscard]] constexpr char const *data() const noexcept
        {
            return data_.data();
        }

        [[nodiscard]] constexpr std::string_view view() const noexcept
        {
            return std::string_view{data_.data(), length_};
        }

        [[nodiscard]] constexpr bool operator==(FixedString const &other) const noexcept
        {
            return view() == other.view();
        }

    private:
        std::array<char, Capacity> data_{};
        std::size_t length_{0U};
    };

    static_assert(std::is_trivially_copyable_v<FixedString<32U>>);
    static_assert(std::is_trivially_destructible_v<FixedString<32U>>);
} // namespace foundation::core
