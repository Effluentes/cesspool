#include <catch2/catch_test_macros.hpp>

#include <cloud/device_api/BinaryPayloadCodec.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace
{
    using cloud::device_api::BinaryPayloadCodec;
    using cloud::device_api::ConfigurationRequest;
    using cloud::device_api::ConfigurationResponse;
    using cloud::device_api::ResponseKind;
    using cloud::device_api::interface::CodecError;

    constexpr std::size_t CRC_SIZE = 4U;
    // Header, kind, revision, poll interval and three settings come first.
    constexpr std::size_t CLAIM_CODE_LENGTH_OFFSET = 14U;

    std::vector<std::byte> encode(ConfigurationResponse const &response)
    {
        std::vector<std::byte> frame(BinaryPayloadCodec::MAX_RESPONSE_SIZE);
        const auto size = BinaryPayloadCodec::encodeResponse(response, frame);
        REQUIRE(size.has_value());
        frame.resize(*size);
        return frame;
    }

    std::vector<std::byte> encode(ConfigurationRequest const &request)
    {
        std::vector<std::byte> frame(BinaryPayloadCodec::MAX_REQUEST_SIZE);
        const auto size = BinaryPayloadCodec{}.encodeRequest(request, frame);
        REQUIRE(size.has_value());
        frame.resize(*size);
        return frame;
    }

    // Replaces the checksum, so only the field checks can reject the frame.
    void reseal(std::vector<std::byte> &frame)
    {
        const auto content = std::span{frame}.first(frame.size() - CRC_SIZE);
        const auto crc = foundation::core::crc32(content);
        for (std::size_t index = 0U; index < CRC_SIZE; ++index)
        {
            frame[content.size() + index] = static_cast<std::byte>((crc >> (8U * index)) & 0xFFU);
        }
    }

    auto decode(std::span<std::byte const> frame)
    {
        return BinaryPayloadCodec{}.decodeResponse(BinaryPayloadCodec::CONTENT_TYPE, frame);
    }

    void requireMalformed(std::span<std::byte const> frame)
    {
        const auto decoded = decode(frame);
        REQUIRE_FALSE(decoded.has_value());
        REQUIRE(decoded.error() == CodecError::malformed);
    }

    ConfigurationResponse configuredResponse()
    {
        ConfigurationResponse response{};
        response.kind = ResponseKind::configured;
        response.revision = 0x12345678U;
        response.pollSeconds = 900U;
        response.preferences.language = configuration::settings::Language::polish;
        response.preferences.screensaverScreen = configuration::settings::ScreensaverScreen::sensors;
        response.preferences.homeScreen = configuration::settings::HomeScreen::tankLevel;
        return response;
    }

    ConfigurationRequest sampleRequest(std::string_view deviceId)
    {
        ConfigurationRequest request{};
        request.knownRevision = 0x01020304U;
        REQUIRE(request.deviceId.assign(deviceId));
        return request;
    }
} // namespace

TEST_CASE("Binary server response restores every field", "[cloud][codec][unit]")
{
    auto response = configuredResponse();
    REQUIRE(response.claimCode.assign("ABCD1234"));
    for (std::uint8_t id = 1U; id <= configuration::rnd_flags::FlagOverrides::CAPACITY; ++id)
    {
        REQUIRE(response.flags.add({.id = id, .value = 0xFFU, .remainingSeconds = 0xABCDU}));
    }

    const auto frame = encode(response);
    REQUIRE(frame.size() == BinaryPayloadCodec::MAX_RESPONSE_SIZE);
    const auto decoded = decode(frame);
    REQUIRE(decoded.has_value());
    REQUIRE(decoded->kind == response.kind);
    REQUIRE(decoded->revision == response.revision);
    REQUIRE(decoded->pollSeconds == response.pollSeconds);
    REQUIRE(decoded->preferences == response.preferences);
    REQUIRE(decoded->claimCode == response.claimCode);
    REQUIRE(std::ranges::equal(decoded->flags.items(), response.flags.items()));
}

TEST_CASE("Binary server response rejects every single-byte corruption", "[cloud][codec][security][unit]")
{
    auto response = configuredResponse();
    REQUIRE(response.flags.add({.id = 1U, .value = 5U, .remainingSeconds = 60U}));
    auto frame = encode(response);
    for (std::size_t index = 0U; index < frame.size(); ++index)
    {
        CAPTURE(index);
        frame[index] ^= std::byte{0x01U};
        requireMalformed(frame);
        frame[index] ^= std::byte{0x01U};
    }
    for (std::size_t length = 0U; length < frame.size(); ++length)
    {
        CAPTURE(length);
        requireMalformed(std::span{frame}.first(length));
    }
    REQUIRE(decode(frame).has_value());
}

TEST_CASE("Binary server response validates fields even when the checksum matches", "[cloud][codec][security][unit]")
{
    auto response = configuredResponse();

    SECTION("unknown response kind")
    {
        response.kind = static_cast<ResponseKind>(3U);
        requireMalformed(encode(response));
    }
    SECTION("unknown language")
    {
        response.preferences.language = configuration::settings::Language::count;
        requireMalformed(encode(response));
    }
    SECTION("unknown screensaver")
    {
        response.preferences.screensaverScreen = configuration::settings::ScreensaverScreen::count;
        requireMalformed(encode(response));
    }
    SECTION("unknown home screen")
    {
        response.preferences.homeScreen = configuration::settings::HomeScreen::count;
        requireMalformed(encode(response));
    }
    SECTION("claim without a code")
    {
        response.kind = ResponseKind::awaitingClaim;
        requireMalformed(encode(response));
        REQUIRE(response.claimCode.assign("A1"));
        REQUIRE(decode(encode(response)).has_value());
    }
    SECTION("claim code longer than the frame")
    {
        auto frame = encode(response);
        frame[CLAIM_CODE_LENGTH_OFFSET] = std::byte{200U};
        reseal(frame);
        requireMalformed(frame);
    }
    SECTION("claim code longer than the device can store")
    {
        auto frame = encode(response);
        const auto tooLong = cloud::device_api::MAX_CLAIM_CODE_LENGTH + 1U;
        frame[CLAIM_CODE_LENGTH_OFFSET] = static_cast<std::byte>(tooLong);
        frame.insert(frame.begin() + CLAIM_CODE_LENGTH_OFFSET + 1, tooLong, std::byte{'A'});
        reseal(frame);
        requireMalformed(frame);
    }
    SECTION("fewer flags than announced")
    {
        auto frame = encode(response);
        frame[frame.size() - CRC_SIZE - 1U] = std::byte{1U};
        reseal(frame);
        requireMalformed(frame);
    }
    SECTION("more flags than the device can store")
    {
        constexpr std::size_t TOO_MANY = configuration::rnd_flags::FlagOverrides::CAPACITY + 1U;
        auto frame = encode(response);
        frame[frame.size() - CRC_SIZE - 1U] = static_cast<std::byte>(TOO_MANY);
        frame.resize(frame.size() + (TOO_MANY * BinaryPayloadCodec::FLAG_SIZE), std::byte{1U});
        reseal(frame);
        requireMalformed(frame);
    }
    SECTION("unexpected data at the end")
    {
        auto frame = encode(response);
        frame.push_back(std::byte{0U});
        reseal(frame);
        requireMalformed(frame);
    }
}

TEST_CASE("Binary server response passes unknown flags on", "[cloud][codec][unit]")
{
    // An older device must keep working when the server already knows newer flags.
    auto response = configuredResponse();
    REQUIRE(response.flags.add({.id = 250U, .value = 99U, .remainingSeconds = 0U}));
    const auto decoded = decode(encode(response));
    REQUIRE(decoded.has_value());
    REQUIRE(decoded->flags.items().size() == 1U);
    REQUIRE(decoded->flags.items().front().id == 250U);
}

TEST_CASE("Binary codec accepts only its own content type", "[cloud][codec][unit]")
{
    const BinaryPayloadCodec codec{};
    const auto frame = encode(configuredResponse());
    for (const std::string_view contentType : {"", "application/json", "application/vnd.cesspool.config.v1"})
    {
        CAPTURE(contentType);
        const auto decoded = codec.decodeResponse(contentType, frame);
        REQUIRE_FALSE(decoded.has_value());
        REQUIRE(decoded.error() == CodecError::unsupportedFormat);
    }

    REQUIRE(codec.requestContentType() == BinaryPayloadCodec::CONTENT_TYPE);
    std::array<std::string_view, 2U> formats{};
    REQUIRE(codec.acceptedContentTypes(formats) == 1U);
    REQUIRE(formats[0U] == BinaryPayloadCodec::CONTENT_TYPE);
    REQUIRE(codec.acceptedContentTypes({}) == 0U);
}

TEST_CASE("Binary device request has a fixed wire layout", "[cloud][codec][unit]")
{
    // Server implementations depend on these exact bytes.
    const std::array<std::byte, 11U> expected{
        std::byte{'C'}, std::byte{'S'},
        std::byte{2U}, // format version
        std::byte{1U}, // message type: request
        std::byte{4U}, std::byte{3U}, std::byte{2U}, std::byte{1U}, // revision, little-endian
        std::byte{2U}, // device ID length
        std::byte{'a'}, std::byte{'b'}};

    auto frame = encode(sampleRequest("ab"));
    REQUIRE(frame.size() == expected.size() + CRC_SIZE);
    REQUIRE(std::ranges::equal(std::span{frame}.first(expected.size()), expected));

    // The checksum covers everything before it.
    const auto original = frame;
    reseal(frame);
    REQUIRE(frame == original);
}

TEST_CASE("Binary device request can be read by a server", "[cloud][codec][unit]")
{
    const std::string longestId(device::identity::MAX_DEVICE_ID_LENGTH, 'd');
    const auto frame = encode(sampleRequest(longestId));
    REQUIRE(frame.size() == BinaryPayloadCodec::MAX_REQUEST_SIZE);

    const auto decoded = BinaryPayloadCodec::decodeRequest(frame);
    REQUIRE(decoded.has_value());
    REQUIRE(decoded->knownRevision == 0x01020304U);
    REQUIRE(decoded->deviceId.view() == longestId);

    REQUIRE_FALSE(BinaryPayloadCodec::decodeRequest(encode(sampleRequest(""))).has_value());
    REQUIRE_FALSE(BinaryPayloadCodec::decodeRequest(std::span{frame}.first(frame.size() - 1U)).has_value());
}

TEST_CASE("Binary requests and responses cannot be confused", "[cloud][codec][security][unit]")
{
    requireMalformed(encode(sampleRequest("device")));
    REQUIRE_FALSE(BinaryPayloadCodec::decodeRequest(encode(configuredResponse())).has_value());
}

TEST_CASE("Binary codec reports a buffer that is too small", "[cloud][codec][unit]")
{
    const auto request = sampleRequest("device");
    const auto required = encode(request).size();
    std::vector<std::byte> buffer(required);
    for (std::size_t size = 0U; size < required; ++size)
    {
        CAPTURE(size);
        const auto result = BinaryPayloadCodec{}.encodeRequest(request, std::span{buffer}.first(size));
        REQUIRE_FALSE(result.has_value());
        REQUIRE(result.error() == CodecError::bufferTooSmall);
    }
    REQUIRE(BinaryPayloadCodec{}.encodeRequest(request, buffer) == required);
}
