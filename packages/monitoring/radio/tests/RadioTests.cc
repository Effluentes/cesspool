#include <catch2/catch_test_macros.hpp>

#include <monitoring/radio/RadioV1.hh>

namespace
{
    using namespace monitoring::radio;
    using namespace std::chrono_literals;

    struct ScriptedEntropy final : security::entropy::interface::EntropySource
    {
        std::uint32_t value{0x01020304U};
        std::uint32_t next() noexcept override { return value++; }
    };

    // The provider is a test double, not a MAC implementation. Check exactly what is passed
    // to it, including the complete header. PSA interoperability needs the target provider.
    struct RecordingProvider final : interface::Authenticator
    {
        mutable Response recorded{};
        mutable std::size_t length{};
        bool available{true};

        bool sign(Bytes data, std::span<Byte, TAG_SIZE> tag) const noexcept override
        {
            if (!available || data.size() > recorded.size())
            {
                return false;
            }
            std::ranges::copy(data, recorded.begin());
            length = data.size();
            std::ranges::fill(tag, 0x55U);
            return true;
        }

        bool verify(Bytes data, std::span<Byte const, TAG_SIZE> tag) const noexcept override
        {
            return available && std::ranges::equal(data, Bytes{recorded}.first(length)) &&
                   std::ranges::all_of(tag, [](Byte b) { return b == 0x55U; });
        }
    };

    TEST_CASE("Radio v1 uses network order and binds a response to a single poll", "[telemetry][radio]")
    {
        ScriptedEntropy entropy;
        RecordingProvider auth;
        Poller master{auth, entropy};
        auto const request = master.begin(1s);
        REQUIRE(request);
        constexpr std::array<Byte, 8U> header{'C', 'L', 1, 1, 1, 2, 3, 4};
        REQUIRE(std::ranges::equal(Bytes{*request}.first(header.size()), header));
        auto const answer = respond(*request, auth, []
        {
            return std::optional{Reading{0ms, 0x01020304U, 0x05060708U, {1800}}};
        });
        REQUIRE(answer);
        constexpr std::array<Byte, 10U> fields{1, 2, 3, 4, 5, 6, 7, 8, 0x07, 0x08};
        CHECK(std::ranges::equal(Bytes{*answer}.subspan(20U, fields.size()), fields));
        auto const reading = master.accept(*answer);
        REQUIRE(reading);
        CHECK(reading->poll == 1s);
        CHECK(reading->session == 0x01020304U);
        CHECK(reading->sequence == 0x05060708U);
        CHECK(reading->level.value == 1800);
        CHECK(master.accept(*answer) == std::unexpected(Error::mismatch));
    }

    TEST_CASE("Radio v1 rejects stale challenges and fails closed without the provider", "[telemetry][radio]")
    {
        ScriptedEntropy entropy;
        RecordingProvider auth;
        Poller master{auth, entropy};
        auto const request = master.begin(1s);
        REQUIRE(request);
        unsigned acquisitions{};
        auto acquire = [&]
        {
            ++acquisitions;
            return std::optional{Reading{0ms, 9U, 1U, {0}}};
        };
        CHECK_FALSE(respond(Bytes{*request}.first(5U), auth, acquire));
        auth.available = false;
        CHECK_FALSE(respond(*request, auth, acquire));
        CHECK(acquisitions == 0U);
        auth.available = true;
        auto const old = respond(*request, auth, acquire);
        REQUIRE(old);
        auto const signedData = auth.recorded;
        auto const length = auth.length;
        REQUIRE(master.begin(2s));
        auth.recorded = signedData;
        auth.length = length;
        CHECK(master.accept(*old) == std::unexpected(Error::mismatch));
        auth.available = false;
        CHECK_FALSE(master.begin(3s));
        CHECK(master.accept(*old) == std::unexpected(Error::authentication));
    }
} // namespace
