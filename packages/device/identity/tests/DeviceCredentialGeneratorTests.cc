#include <catch2/catch_test_macros.hpp>

#include <device/identity/DeviceCredentialGenerator.hh>

#include <cstddef>
#include <cstdint>

namespace
{
    // Every byte of the output is different, so a repeated or skipped byte is visible.
    class CountingEntropy final : public security::entropy::interface::EntropySource
    {
    public:
        [[nodiscard]] std::uint32_t next() noexcept override
        {
            const auto base = 4U * calls_;
            ++calls_;
            return (base + 1U) | ((base + 2U) << 8U) | ((base + 3U) << 16U) | ((base + 4U) << 24U);
        }

        [[nodiscard]] std::uint32_t calls() const noexcept
        {
            return calls_;
        }

    private:
        std::uint32_t calls_{0U};
    };
} // namespace

TEST_CASE("Device credential uses every random byte exactly once", "[configuration][credential][security][unit]")
{
    CountingEntropy entropy{};
    const auto credential = device::identity::generateDeviceCredential(entropy);

    REQUIRE(entropy.calls() == 8U);
    for (std::size_t index = 0U; index < credential.bytes.size(); ++index)
    {
        CAPTURE(index);
        REQUIRE(credential.bytes[index] == index + 1U);
    }
    REQUIRE_FALSE(device::identity::generateDeviceCredential(entropy) == credential);
}
