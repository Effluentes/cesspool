#pragma once

#include <cloud/device_api/interface/PayloadCodec.hh>

namespace cloud::device_api
{
    // Transparent decorator: forwards everything to the wrapped codec.
    class PayloadCodecDecorator : public interface::PayloadCodec
    {
    public:
        explicit PayloadCodecDecorator(interface::PayloadCodec const &inner) noexcept : inner_{inner} {}

        [[nodiscard]] std::string_view requestContentType() const noexcept override
        {
            return inner_.requestContentType();
        }

        [[nodiscard]] std::size_t acceptedContentTypes(
            std::span<std::string_view> output) const noexcept override
        {
            return inner_.acceptedContentTypes(output);
        }

        [[nodiscard]] std::expected<std::size_t, interface::CodecError> encodeRequest(
            ConfigurationRequest const &request, std::span<std::byte> output) const noexcept override
        {
            return inner_.encodeRequest(request, output);
        }

        [[nodiscard]] std::expected<ConfigurationResponse, interface::CodecError> decodeResponse(
            std::string_view contentType, std::span<std::byte const> body) const noexcept override
        {
            return inner_.decodeResponse(contentType, body);
        }

    private:
        interface::PayloadCodec const &inner_;
    };

    // Adds one more response format in front of the wrapped codec. The new format becomes
    // the preferred one; every other content type still reaches the inner codec.
    class ResponseFormatDecorator : public PayloadCodecDecorator
    {
    public:
        using PayloadCodecDecorator::PayloadCodecDecorator;

        [[nodiscard]] std::size_t acceptedContentTypes(
            std::span<std::string_view> output) const noexcept final
        {
            if (output.empty())
            {
                return 0U;
            }
            output.front() = formatContentType();
            return 1U + PayloadCodecDecorator::acceptedContentTypes(output.subspan(1U));
        }

        [[nodiscard]] std::expected<ConfigurationResponse, interface::CodecError> decodeResponse(
            std::string_view contentType, std::span<std::byte const> body) const noexcept final
        {
            return contentType == formatContentType()
                       ? decodeFormat(body)
                       : PayloadCodecDecorator::decodeResponse(contentType, body);
        }

    private:
        [[nodiscard]] virtual std::string_view formatContentType() const noexcept = 0;
        [[nodiscard]] virtual std::expected<ConfigurationResponse, interface::CodecError> decodeFormat(
            std::span<std::byte const> body) const noexcept = 0;
    };
} // namespace cloud::device_api
