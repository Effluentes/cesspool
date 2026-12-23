#include <catch2/catch_test_macros.hpp>

#include <connectivity/provisioning/PairingPasskey.hh>

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <vector>

namespace
{
    using connectivity::provisioning::PairingPasskey;

    class ScriptedEntropy final : public security::entropy::interface::EntropySource
    {
    public:
        ScriptedEntropy(std::initializer_list<std::uint32_t> samples) : samples_{samples} {}

        [[nodiscard]] std::uint32_t next() noexcept override
        {
            // Past the end return an acceptable value, so a faulty caller cannot loop forever.
            return used_ < samples_.size() ? samples_[used_++] : 0U;
        }

        [[nodiscard]] std::size_t used() const noexcept
        {
            return used_;
        }

    private:
        std::vector<std::uint32_t> samples_;
        std::size_t used_{0U};
    };
} // namespace

TEST_CASE("Pairing passkey is always shown with six digits", "[provisioning][passkey][unit]")
{
    REQUIRE(PairingPasskey{}.text().view() == "000000");

    ScriptedEntropy small{42U};
    const auto passkey = PairingPasskey::generate(small);
    REQUIRE(passkey.value() == 42U);
    REQUIRE(passkey.text().view() == "000042");

    ScriptedEntropy large{7'123'456U};
    REQUIRE(PairingPasskey::generate(large).text().view() == "123456");
}

TEST_CASE("Pairing passkey skips samples that would bias the result", "[provisioning][passkey][unit]")
{
    // 4294 full ranges fit in 32 bits; everything above them must be drawn again.
    constexpr std::uint32_t FIRST_REJECTED = 4'294'000'000U;

    ScriptedEntropy rejected{FIRST_REJECTED, 0xFFFFFFFFU, 123U};
    REQUIRE(PairingPasskey::generate(rejected).value() == 123U);
    REQUIRE(rejected.used() == 3U);

    ScriptedEntropy accepted{FIRST_REJECTED - 1U, 123U};
    REQUIRE(PairingPasskey::generate(accepted).value() == 999'999U);
    REQUIRE(accepted.used() == 1U);
}
