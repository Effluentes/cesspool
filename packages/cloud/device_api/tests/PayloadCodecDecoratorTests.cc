#include <catch2/catch_test_macros.hpp>

#include <cloud/device_api/BinaryPayloadCodec.hh>
#include <cloud/device_api/PayloadCodecDecorator.hh>

#include <array>
#include <cstddef>
#include <expected>
#include <span>
#include <string_view>

namespace
{
    using cloud::device_api::BinaryPayloadCodec;
    using cloud::device_api::interface::CodecError;

    // Minimal text format standing in for JSON or CBOR: the body is just "pl" or "en".
    class TextFormat final : public cloud::device_api::ResponseFormatDecorator
    {
    public:
        using cloud::device_api::ResponseFormatDecorator::ResponseFormatDecorator;

    private:
        [[nodiscard]] std::string_view formatContentType() const noexcept override
        {
            return "text/plain";
        }

        [[nodiscard]] std::expected<cloud::device_api::ConfigurationResponse, CodecError> decodeFormat(
            std::span<std::byte const> body) const noexcept override
        {
            if (body.size() != 2U)
            {
                return std::unexpected(CodecError::malformed);
            }
            cloud::device_api::ConfigurationResponse response{};
            response.kind = cloud::device_api::ResponseKind::configured;
            response.preferences.language = body[0U] == std::byte{'p'} ? configuration::settings::Language::polish
                                                                   : configuration::settings::Language::english;
            return response;
        }
    };

    constexpr std::array<std::byte, 2U> POLISH{std::byte{'p'}, std::byte{'l'}};
} // namespace

TEST_CASE("Additional response format is preferred over the wrapped one", "[cloud][decorator][unit]")
{
    const BinaryPayloadCodec binary{};
    const TextFormat codec{binary};

    std::array<std::string_view, 4U> formats{};
    REQUIRE(codec.acceptedContentTypes(formats) == 2U);
    REQUIRE(formats[0U] == "text/plain");
    REQUIRE(formats[1U] == BinaryPayloadCodec::CONTENT_TYPE);

    // Formats that do not fit are left out instead of overflowing the list.
    std::array<std::string_view, 1U> single{};
    REQUIRE(codec.acceptedContentTypes(single) == 1U);
    REQUIRE(single[0U] == "text/plain");
    REQUIRE(codec.acceptedContentTypes({}) == 0U);
}

TEST_CASE("Response is decoded by the format it was sent in", "[cloud][decorator][unit]")
{
    const BinaryPayloadCodec binary{};
    const TextFormat codec{binary};

    const auto fromText = codec.decodeResponse("text/plain", POLISH);
    REQUIRE(fromText.has_value());
    REQUIRE(fromText->preferences.language == configuration::settings::Language::polish);

    std::array<std::byte, BinaryPayloadCodec::MAX_RESPONSE_SIZE> buffer{};
    const auto size = BinaryPayloadCodec::encodeResponse({}, buffer);
    REQUIRE(size.has_value());
    const auto frame = std::span{buffer}.first(*size);
    REQUIRE(codec.decodeResponse(BinaryPayloadCodec::CONTENT_TYPE, frame).has_value());

    // An error of the new format is final; the wrapped codec does not get a second try.
    REQUIRE(codec.decodeResponse("text/plain", frame).error() == CodecError::malformed);
    REQUIRE(codec.decodeResponse("application/unknown", POLISH).error() == CodecError::unsupportedFormat);
}

TEST_CASE("Decorated codec sends requests in the original format", "[cloud][decorator][unit]")
{
    const BinaryPayloadCodec binary{};
    const TextFormat codec{binary};
    REQUIRE(codec.requestContentType() == BinaryPayloadCodec::CONTENT_TYPE);

    cloud::device_api::ConfigurationRequest request{};
    REQUIRE(request.deviceId.assign("device"));
    std::array<std::byte, BinaryPayloadCodec::MAX_REQUEST_SIZE> direct{};
    std::array<std::byte, BinaryPayloadCodec::MAX_REQUEST_SIZE> decorated{};
    const auto directSize = binary.encodeRequest(request, direct);
    const auto decoratedSize = codec.encodeRequest(request, decorated);
    REQUIRE(directSize.has_value());
    REQUIRE(decoratedSize.has_value());
    REQUIRE(*decoratedSize == *directSize);
    REQUIRE(decorated == direct);
}
