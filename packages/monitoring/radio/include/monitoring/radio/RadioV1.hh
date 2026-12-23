#pragma once

#include <monitoring/level/Level.hh>
#include <monitoring/radio/interface/Authenticator.hh>
#include <security/entropy/interface/EntropySource.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>

namespace monitoring::radio
{
    using level::Reading;
    using level::Time;
    using level::ValidatedSample;

    using Challenge = std::array<Byte, 16U>;
    inline constexpr Byte SCHEMA_VERSION = 1U;
    inline constexpr std::size_t HEADER_SIZE = 4U + Challenge{}.size();
    using Request = std::array<Byte, HEADER_SIZE + TAG_SIZE>;
    using Response = std::array<Byte, HEADER_SIZE + 10U + TAG_SIZE>;
    static_assert(Response{}.size() + 3U <= 64U); // CC1101 length and two status bytes.

    enum class Error : Byte { format, authentication, mismatch, invalidSample, unavailable };

    namespace detail
    {
        inline void put32(std::span<Byte, 4U> out, std::uint32_t value) noexcept
        {
            for (std::size_t i = 4U; i > 0U; --i)
            {
                out[i - 1U] = static_cast<Byte>(value & 0xffU);
                value >>= 8U;
            }
        }

        [[nodiscard]] inline std::uint32_t get32(std::span<Byte const, 4U> in) noexcept
        {
            std::uint32_t result{};
            for (auto byte : in)
            {
                result = (result << 8U) | byte;
            }
            return result;
        }

        template <std::size_t N>
        [[nodiscard]] inline bool seal(std::array<Byte, N> &frame, Challenge const &challenge,
                                       interface::Authenticator const &auth) noexcept
        {
            frame[0] = 'C';
            frame[1] = 'L';
            frame[2] = SCHEMA_VERSION;
            frame[3] = N == Request{}.size() ? 1U : 2U;
            std::ranges::copy(challenge, frame.begin() + 4);
            return auth.sign(Bytes{frame}.first(N - TAG_SIZE), std::span{frame}.template last<TAG_SIZE>());
        }

        template <typename Frame>
        [[nodiscard]] inline std::expected<Challenge, Error> open(Bytes frame, interface::Authenticator const &auth) noexcept
        {
            constexpr Byte TYPE = Frame{}.size() == Request{}.size() ? 1U : 2U;
            if (frame.size() != Frame{}.size() || frame[0] != 'C' || frame[1] != 'L' ||
                frame[2] != SCHEMA_VERSION || frame[3] != TYPE)
            {
                return std::unexpected(Error::format);
            }
            if (!auth.verify(frame.first(frame.size() - TAG_SIZE), frame.last<TAG_SIZE>()))
            {
                return std::unexpected(Error::authentication);
            }
            Challenge result{};
            std::ranges::copy(frame.subspan(4U, result.size()), result.begin());
            return result;
        }
    } // namespace detail

    class Poller final
    {
    public:
        Poller(interface::Authenticator const &auth, security::entropy::interface::EntropySource &entropy) noexcept
            : auth_(auth), entropy_(entropy) {}

        [[nodiscard]] std::expected<Request, Error> begin(Time poll) noexcept
        {
            pending_.reset();
            for (std::size_t i = 0U; i < challenge_.size(); i += 4U)
            {
                detail::put32(std::span<Byte, 4U>{challenge_.data() + i, 4U}, entropy_.next());
            }
            Request request{};
            if (!detail::seal(request, challenge_, auth_))
            {
                return std::unexpected(Error::unavailable);
            }
            pending_ = poll;
            return request;
        }

        // Freshness and sequence policy still run in decide() at dispatch time.
        [[nodiscard]] std::expected<Reading, Error> accept(Bytes frame) noexcept
        {
            auto const challenge = detail::open<Response>(frame, auth_);
            if (!challenge)
            {
                return std::unexpected(challenge.error());
            }
            if (!pending_ || *challenge != challenge_)
            {
                return std::unexpected(Error::mismatch);
            }
            Reading result{*pending_, detail::get32(frame.subspan<20, 4>()),
                           detail::get32(frame.subspan<24, 4>()), {(frame[28] << 8) | frame[29]}};
            if (!ValidatedSample::validate(result))
            {
                return std::unexpected(Error::invalidSample);
            }
            pending_.reset();
            return result;
        }

    private:
        interface::Authenticator const &auth_;
        security::entropy::interface::EntropySource &entropy_;
        Challenge challenge_{};
        std::optional<Time> pending_{};
    };

    // Acquire only after request verification. The slave never supplies the master's timestamp.
    template <typename Acquire>
    [[nodiscard]] std::expected<Response, Error> respond(
        Bytes request, interface::Authenticator const &auth, Acquire acquire) noexcept
    {
        auto const challenge = detail::open<Request>(request, auth);
        if (!challenge)
        {
            return std::unexpected(challenge.error());
        }
        auto const raw = acquire();
        if (!raw || !ValidatedSample::validate(*raw))
        {
            return std::unexpected(Error::invalidSample);
        }
        Response response{};
        detail::put32(std::span{response}.subspan<20, 4>(), raw->session);
        detail::put32(std::span{response}.subspan<24, 4>(), raw->sequence);
        response[28] = static_cast<Byte>(raw->level.value >> 8);
        response[29] = static_cast<Byte>(raw->level.value & 0xff);
        if (!detail::seal(response, *challenge, auth))
        {
            return std::unexpected(Error::unavailable);
        }
        return response;
    }
} // namespace monitoring::radio
