#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <version>

#ifdef __cpp_lib_inplace_vector
#include <inplace_vector>
#endif
#ifdef __cpp_lib_mdspan
#include <mdspan>
#endif

namespace monitoring::level
{
    // Interleaved channels. No partial matrix view: only complete frames can be appended.
    template <typename T, std::size_t Frames, std::size_t Channels = 1U>
    class SampleWindow final
    {
        static_assert(Frames > 0U && Channels > 0U);

    public:
        [[nodiscard]] constexpr bool append(std::span<T const, Channels> frame) noexcept
        {
            if (size_ == Frames)
            {
                return false;
            }
            for (std::size_t i = 0U; i < Channels; ++i)
            {
#ifdef __cpp_lib_inplace_vector
                data_.unchecked_push_back(frame[i]);
#else
                data_[size_ * Channels + i] = frame[i];
#endif
            }
            ++size_;
            return true;
        }

        [[nodiscard]] constexpr std::span<T const> samples() const & noexcept
        {
            return {data_.data(), size_ * Channels};
        }
        std::span<T const> samples() const && = delete;

#ifdef __cpp_lib_mdspan
        [[nodiscard]] constexpr auto matrix() const & noexcept
        {
            using Shape = std::extents<std::size_t, std::dynamic_extent, Channels>;
            return std::mdspan<T const, Shape>{data_.data(), size_};
        }
        void matrix() const && = delete;
#endif

    private:
#ifdef __cpp_lib_inplace_vector
        std::inplace_vector<T, Frames * Channels> data_{};
#else
        std::array<T, Frames * Channels> data_{};
#endif
        std::size_t size_{};
    };
} // namespace monitoring::level
