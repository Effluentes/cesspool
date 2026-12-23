#pragma once

#include <cloud/device_api/Messages.hh>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>

namespace cloud::device_api::interface
{
    enum class CodecError : std::uint8_t
    {
        bufferTooSmall,
        unsupportedFormat,
        malformed
    };

    // Stateless and thread-safe: responses are decoded on the network task.
    class PayloadCodec
    {
    public:
        virtual ~PayloadCodec() = default;

        [[nodiscard]] virtual std::string_view requestContentType() const noexcept = 0;

        // Writes supported response formats in order of preference; returns how many were written.
        [[nodiscard]] virtual std::size_t acceptedContentTypes(
            std::span<std::string_view> output) const noexcept = 0;

        [[nodiscard]] virtual std::expected<std::size_t, CodecError> encodeRequest(
            ConfigurationRequest const &request, std::span<std::byte> output) const noexcept = 0;

        [[nodiscard]] virtual std::expected<ConfigurationResponse, CodecError> decodeResponse(
            std::string_view contentType, std::span<std::byte const> body) const noexcept = 0;
    };
} // namespace cloud::device_api::interface
