#pragma once

#include <cloud/device_api/interface/PayloadCodec.hh>
#include <foundation/core/Crc32.hh>

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>
#include <utility>

namespace cloud::device_api
{
    // Little-endian frame: 'C' 'S', version, message type, payload, CRC-32 of all prior bytes.
    // Request payload:  knownRevision u32, deviceIdLength u8, deviceId.
    // Response payload: kind u8, revision u32, pollSeconds u16, language u8,
    //                   screensaverScreen u8, homeScreen u8, claimCodeLength u8, claimCode,
    //                   flagCount u8, then per flag: id u8, value u8, remainingSeconds u16.
    class BinaryPayloadCodec final : public interface::PayloadCodec
    {
    public:
        using CodecError = interface::CodecError;

        static constexpr std::string_view CONTENT_TYPE = "application/vnd.cesspool.config.v2";
        static constexpr std::uint8_t VERSION = 2U;
        static constexpr std::size_t MAX_REQUEST_SIZE = 4U + 4U + 1U + device::identity::MAX_DEVICE_ID_LENGTH + 4U;
        static constexpr std::size_t FLAG_SIZE = 4U;
        static constexpr std::size_t MAX_RESPONSE_SIZE =
            4U + 11U + MAX_CLAIM_CODE_LENGTH + 1U +
            (configuration::rnd_flags::FlagOverrides::CAPACITY * FLAG_SIZE) + 4U;

        [[nodiscard]] std::string_view requestContentType() const noexcept override
        {
            return CONTENT_TYPE;
        }

        [[nodiscard]] std::size_t acceptedContentTypes(
            std::span<std::string_view> output) const noexcept override
        {
            if (output.empty())
            {
                return 0U;
            }
            output.front() = CONTENT_TYPE;
            return 1U;
        }

        [[nodiscard]] std::expected<std::size_t, CodecError> encodeRequest(
            ConfigurationRequest const &request, std::span<std::byte> output) const noexcept override
        {
            Writer writer{output, MessageType::request};
            writer.put(request.knownRevision);
            writer.put(request.deviceId.view());
            return writer.finish();
        }

        [[nodiscard]] std::expected<ConfigurationResponse, CodecError> decodeResponse(
            std::string_view contentType, std::span<std::byte const> body) const noexcept override
        {
            if (contentType != CONTENT_TYPE)
            {
                return std::unexpected(CodecError::unsupportedFormat);
            }

            Reader reader{body, MessageType::response};
            ConfigurationResponse response{};
            const auto kind = reader.take<std::uint8_t>();
            response.revision = reader.take<std::uint32_t>();
            response.pollSeconds = reader.take<std::uint16_t>();
            response.preferences.language = static_cast<configuration::settings::Language>(reader.take<std::uint8_t>());
            response.preferences.screensaverScreen =
                static_cast<configuration::settings::ScreensaverScreen>(reader.take<std::uint8_t>());
            response.preferences.homeScreen =
                static_cast<configuration::settings::HomeScreen>(reader.take<std::uint8_t>());
            reader.take(response.claimCode);
            // Meaning is checked later by FlagStore: a newer server may know more flags.
            bool flagsFit = true;
            for (auto count = reader.take<std::uint8_t>(); count > 0U && flagsFit; --count)
            {
                const auto id = reader.take<std::uint8_t>();
                const auto value = reader.take<std::uint8_t>();
                const auto remainingSeconds = reader.take<std::uint16_t>();
                flagsFit = response.flags.add({.id = id, .value = value, .remainingSeconds = remainingSeconds});
            }

            if (!reader.complete() || !flagsFit || kind > std::to_underlying(ResponseKind::notModified) ||
                !configuration::settings::isValid(response.preferences.language) ||
                !configuration::settings::isValid(response.preferences.screensaverScreen) ||
                !configuration::settings::isValid(response.preferences.homeScreen))
            {
                return std::unexpected(CodecError::malformed);
            }
            response.kind = static_cast<ResponseKind>(kind);
            if (response.kind == ResponseKind::awaitingClaim && response.claimCode.empty())
            {
                return std::unexpected(CodecError::malformed);
            }
            return response;
        }

        // Server half of the protocol, used by component tests and as the backend reference.
        [[nodiscard]] static std::expected<ConfigurationRequest, CodecError> decodeRequest(
            std::span<std::byte const> body) noexcept
        {
            Reader reader{body, MessageType::request};
            ConfigurationRequest request{};
            request.knownRevision = reader.take<std::uint32_t>();
            reader.take(request.deviceId);
            if (!reader.complete() || request.deviceId.empty())
            {
                return std::unexpected(CodecError::malformed);
            }
            return request;
        }

        [[nodiscard]] static std::expected<std::size_t, CodecError> encodeResponse(
            ConfigurationResponse const &response, std::span<std::byte> output) noexcept
        {
            Writer writer{output, MessageType::response};
            writer.put(std::to_underlying(response.kind));
            writer.put(response.revision);
            writer.put(response.pollSeconds);
            writer.put(std::to_underlying(response.preferences.language));
            writer.put(std::to_underlying(response.preferences.screensaverScreen));
            writer.put(std::to_underlying(response.preferences.homeScreen));
            writer.put(response.claimCode.view());
            writer.put(static_cast<std::uint8_t>(response.flags.items().size()));
            for (auto const &flag : response.flags.items())
            {
                writer.put(flag.id);
                writer.put(flag.value);
                writer.put(flag.remainingSeconds);
            }
            return writer.finish();
        }

    private:
        enum class MessageType : std::uint8_t
        {
            request = 1,
            response
        };

        static constexpr std::size_t HEADER_SIZE = 4U;
        static constexpr std::size_t CRC_SIZE = sizeof(std::uint32_t);

        [[nodiscard]] static constexpr std::array<std::byte, HEADER_SIZE> header(MessageType type) noexcept
        {
            return {std::byte{'C'}, std::byte{'S'}, std::byte{VERSION}, std::byte{std::to_underlying(type)}};
        }

        // Bounds-checked: after the first overflow every further operation is a no-op.
        class Writer final
        {
        public:
            Writer(std::span<std::byte> output, MessageType type) noexcept : output_{output}
            {
                for (const auto value : header(type))
                {
                    append(value);
                }
            }

            template <std::unsigned_integral T>
            void put(T value) noexcept
            {
                const std::uint32_t wide = value;
                for (std::size_t index = 0U; index < sizeof(T); ++index)
                {
                    append(static_cast<std::byte>((wide >> (8U * index)) & 0xFFU));
                }
            }

            void put(std::string_view text) noexcept
            {
                append(static_cast<std::byte>(text.size()));
                for (const char ch : text)
                {
                    append(static_cast<std::byte>(ch));
                }
            }

            [[nodiscard]] std::expected<std::size_t, CodecError> finish() noexcept
            {
                if (!overflow_)
                {
                    put(foundation::core::crc32(output_.first(position_)));
                }
                if (overflow_)
                {
                    return std::unexpected(CodecError::bufferTooSmall);
                }
                return position_;
            }

        private:
            void append(std::byte value) noexcept
            {
                if (overflow_ || position_ >= output_.size())
                {
                    overflow_ = true;
                    return;
                }
                output_[position_] = value;
                ++position_;
            }

            std::span<std::byte> output_;
            std::size_t position_{0U};
            bool overflow_{false};
        };

        // Bounds-checked: any violation makes complete() return false.
        class Reader final
        {
        public:
            Reader(std::span<std::byte const> frame, MessageType type) noexcept
            {
                const auto expectedHeader = header(type);
                if (frame.size() < HEADER_SIZE + CRC_SIZE ||
                    !std::ranges::equal(frame.first(HEADER_SIZE), expectedHeader))
                {
                    return;
                }

                const auto content = frame.first(frame.size() - CRC_SIZE);
                remaining_ = frame.last(CRC_SIZE);
                valid_ = true;
                const auto expectedCrc = take<std::uint32_t>();
                valid_ = expectedCrc == foundation::core::crc32(content);
                remaining_ = content.subspan(HEADER_SIZE);
            }

            template <std::unsigned_integral T>
            [[nodiscard]] T take() noexcept
            {
                if (!valid_ || remaining_.size() < sizeof(T))
                {
                    valid_ = false;
                    return T{0U};
                }
                std::uint32_t value = 0U;
                for (std::size_t index = 0U; index < sizeof(T); ++index)
                {
                    value |= std::to_integer<std::uint32_t>(remaining_[index]) << (8U * index);
                }
                remaining_ = remaining_.subspan(sizeof(T));
                if constexpr (std::same_as<T, std::uint32_t>)
                {
                    return value;
                }
                else
                {
                    return static_cast<T>(value);
                }
            }

            template <std::size_t Capacity>
            void take(foundation::core::FixedString<Capacity> &output) noexcept
            {
                const auto length = std::size_t{take<std::uint8_t>()};
                if (!valid_ || length > Capacity || length > remaining_.size())
                {
                    valid_ = false;
                    return;
                }
                std::array<char, Capacity> text{};
                std::ranges::transform(
                    remaining_.first(length),
                    text.begin(),
                    [](std::byte value) noexcept { return std::to_integer<char>(value); });
                (void)output.assign(std::string_view{text.data(), length});
                remaining_ = remaining_.subspan(length);
            }

            [[nodiscard]] bool complete() const noexcept
            {
                return valid_ && remaining_.empty();
            }

        private:
            std::span<std::byte const> remaining_{};
            bool valid_{false};
        };
    };
} // namespace cloud::device_api
