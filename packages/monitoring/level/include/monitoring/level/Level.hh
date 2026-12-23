#pragma once

#include <chrono>
#include <cstdint>
#include <expected>
#include <optional>

namespace monitoring::level
{
    using Time = std::chrono::milliseconds;

    struct Millimetres
    {
        std::int32_t value{};
        constexpr bool operator==(Millimetres const &) const = default;
    };

    struct Reading
    {
        Time poll{};
        std::uint32_t session{};
        std::uint32_t sequence{};
        Millimetres level{};
        constexpr bool operator==(Reading const &) const = default;
    };

    enum class Reason : std::uint8_t
    {
        polled, elapsed, expired, clockRegression, invalidReading, unmatchedPoll, late,
        outOfOrder, raised, cleared, held
    };

    class ValidatedSample final
    {
    public:
        [[nodiscard]] static constexpr std::expected<ValidatedSample, Reason> validate(Reading raw) noexcept
        {
            if (raw.session == 0U || raw.sequence == 0U || raw.level.value < 0 || raw.level.value > 2000)
            {
                return std::unexpected(Reason::invalidReading);
            }
            return ValidatedSample{raw};
        }

        // Bench sensors already report millimetres. Keep calibration after validation.
        [[nodiscard]] constexpr Millimetres calibrated() const noexcept { return level_; }

    private:
        explicit constexpr ValidatedSample(Reading raw) noexcept : level_(raw.level) {}
        Millimetres level_;
    };

    struct Policy
    {
        std::uint32_t version{1U};
        Millimetres raiseAt{1800};
        Millimetres clearAt{1500};
        Time responseLimit{750};
        Time staleAfter{3000};

        [[nodiscard]] constexpr bool valid() const noexcept
        {
            return version != 0U && clearAt.value >= 0 && clearAt.value < raiseAt.value &&
                   raiseAt.value <= 2000 && responseLimit > Time{0} && responseLimit < staleAfter;
        }
    };

    inline constexpr Policy BASELINE{};
    inline constexpr Policy SHADOW{.version = 2U, .clearAt = {1600}};
    static_assert(BASELINE.valid() && SHADOW.valid());

    enum class Quality : std::uint8_t { unknown, fresh, stale };
    enum class Kind : std::uint8_t { poll, tick, sample };

    struct Input
    {
        Kind kind{};
        Time now{};
        Reading reading{};
        constexpr bool operator==(Input const &) const = default;
    };

    struct State
    {
        Time now{};
        std::optional<Time> latestPoll{};
        std::optional<Reading> last{};
        Quality quality{Quality::unknown};
        bool alarm{};
        constexpr bool operator==(State const &) const = default;
    };

    struct Decision
    {
        State state{};
        Reason reason{};
        constexpr bool operator==(Decision const &) const = default;
    };

    // A reply is sampled *after* receipt of its poll. The poll time is a conservative lower
    // bound on capture time in the master's clock domain, even across a sensor reboot.
    [[nodiscard]] constexpr Decision decide(State state, Input input, Policy policy = BASELINE) noexcept
    {
        if (input.now < state.now)
        {
            return {state, Reason::clockRegression};
        }
        state.now = input.now;
        bool const expired = state.quality == Quality::fresh && state.last &&
                             state.now - state.last->poll >= policy.staleAfter;
        if (expired)
        {
            state.quality = Quality::stale;
        }
        if (input.kind == Kind::tick)
        {
            return {state, expired ? Reason::expired : Reason::elapsed};
        }
        if (input.kind == Kind::poll)
        {
            if (state.latestPoll && input.now <= *state.latestPoll)
            {
                return {state, Reason::outOfOrder};
            }
            state.latestPoll = input.now;
            return {state, expired ? Reason::expired : Reason::polled};
        }

        auto const &raw = input.reading;
        if (state.latestPoll != raw.poll)
        {
            return {state, Reason::unmatchedPoll};
        }
        if (state.now - raw.poll >= policy.responseLimit)
        {
            return {state, Reason::late};
        }
        if (state.last && (raw.poll <= state.last->poll ||
                           (raw.session == state.last->session && raw.sequence <= state.last->sequence)))
        {
            return {state, Reason::outOfOrder};
        }
        auto const sample = ValidatedSample::validate(raw);
        if (!sample)
        {
            return {state, sample.error()};
        }
        state.last = raw;
        state.quality = Quality::fresh;
        auto const level = sample->calibrated();
        if (!state.alarm && level.value >= policy.raiseAt.value)
        {
            state.alarm = true;
            return {state, Reason::raised};
        }
        if (state.alarm && level.value <= policy.clearAt.value)
        {
            state.alarm = false;
            return {state, Reason::cleared};
        }
        return {state, Reason::held};
    }
} // namespace monitoring::level
