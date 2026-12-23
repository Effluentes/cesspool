#pragma once

#include <foundation/core/FixedString.hh>
#include <security/entropy/interface/EntropySource.hh>

#include <array>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <string_view>

namespace connectivity::provisioning
{
    // Six-digit Bluetooth LE passkey, shown on the device and typed on the phone.
    class PairingPasskey final
    {
    public:
        static constexpr std::size_t DIGITS = 6U;
        static constexpr std::uint32_t RANGE = 1'000'000U;

        constexpr PairingPasskey() noexcept = default;

        [[nodiscard]] static PairingPasskey generate(security::entropy::interface::EntropySource &entropy) noexcept
        {
            // Reject the incomplete top range so every code is equally likely.
            constexpr std::uint32_t UNBIASED_LIMIT = (0xFFFFFFFFU / RANGE) * RANGE;
            auto sample = entropy.next();
            while (sample >= UNBIASED_LIMIT)
            {
                sample = entropy.next();
            }
            return PairingPasskey{sample % RANGE};
        }

        [[nodiscard]] constexpr std::uint32_t value() const noexcept
        {
            return value_;
        }

        [[nodiscard]] constexpr foundation::core::FixedString<DIGITS> text() const noexcept
        {
            std::array<char, DIGITS> digits{};
            auto remaining = value_;
            for (auto &digit : digits | std::views::reverse)
            {
                digit = static_cast<char>('0' + static_cast<int>(remaining % 10U));
                remaining /= 10U;
            }
            foundation::core::FixedString<DIGITS> result{};
            (void)result.assign(std::string_view{digits.data(), digits.size()});
            return result;
        }

    private:
        explicit constexpr PairingPasskey(std::uint32_t value) noexcept : value_{value} {}

        std::uint32_t value_{0U};
    };
} // namespace connectivity::provisioning
