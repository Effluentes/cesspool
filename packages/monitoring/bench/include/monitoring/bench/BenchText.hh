#pragma once

#include <monitoring/level/Recorder.hh>

#include <array>
#include <charconv>
#include <concepts>
#include <optional>
#include <string_view>
#include <system_error>
#include <utility>

// Text fixtures and isolated UART bench only. Not a radio or persisted configuration codec.
namespace monitoring::bench
{
    using level::BASELINE;
    using level::Input;
    using level::Kind;
    using level::Reading;
    using level::Reason;
    using level::Step;
    using level::Time;

    class FrameReader final
    {
    public:
        explicit FrameReader(std::string_view line) noexcept : rest_(line) {}

        [[nodiscard]] bool take(std::string_view prefix) noexcept
        {
            if (!rest_.starts_with(prefix))
            {
                return false;
            }
            rest_.remove_prefix(prefix.size());
            return true;
        }

        template <std::integral T>
        [[nodiscard]] bool number(T &out) noexcept
        {
            if (rest_.empty() || rest_.front() < '0' || rest_.front() > '9' ||
                (rest_.size() > 1U && rest_[0] == '0' && rest_[1] != ' '))
            {
                return false;
            }
            auto const result = std::from_chars(rest_.data(), rest_.data() + rest_.size(), out);
            if (result.ec != std::errc{})
            {
                return false;
            }
            rest_.remove_prefix(static_cast<std::size_t>(result.ptr - rest_.data()));
            return true;
        }

        [[nodiscard]] bool time(Time &out) noexcept
        {
            Time::rep ms{};
            if (!number(ms))
            {
                return false;
            }
            out = Time{ms};
            return true;
        }

        [[nodiscard]] bool reading(Reading &out) noexcept
        {
            return time(out.poll) && take(" ") && number(out.session) && take(" ") &&
                   number(out.sequence) && take(" ") && number(out.level.value) && rest_.empty();
        }

        [[nodiscard]] std::optional<Input> input() noexcept
        {
            Input result{};
            if (take("S "))
            {
                result.kind = Kind::sample;
                if (time(result.now) && take(" ") && reading(result.reading))
                {
                    return result;
                }
                return std::nullopt;
            }
            if (take("T "))
            {
                result.kind = Kind::tick;
            }
            else if (!take("P "))
            {
                return std::nullopt;
            }
            if (time(result.now) && rest_.empty())
            {
                return result;
            }
            return std::nullopt;
        }

    private:
        std::string_view rest_;
    };

    [[nodiscard]] inline std::optional<Reading> response(std::string_view line) noexcept
    {
        FrameReader reader{line};
        Reading raw{};
        if (reader.take("S ") && reader.reading(raw))
        {
            return raw;
        }
        return std::nullopt;
    }

    [[nodiscard]] constexpr std::string_view reason(Reason value) noexcept
    {
        constexpr std::array NAMES{"polled", "elapsed", "expired", "clock-regression", "invalid",
                                   "unmatched", "late", "out-of-order", "raised", "cleared", "held"};
        static_assert(NAMES.size() == std::to_underlying(Reason::held) + 1U);
        return NAMES[std::to_underlying(value)];
    }

    class Line final
    {
    public:
        [[nodiscard]] std::string_view poll(Time when) noexcept
        {
            size_ = 0U;
            text("P ");
            number(when.count());
            return view();
        }

        [[nodiscard]] std::string_view trace(Step const &step) noexcept
        {
            size_ = 0U;
            text("V");
            number(BASELINE.version);
            text(" ");
            number(step.index);
            auto const &event = step.input;
            text(event.kind == Kind::poll ? " P " : event.kind == Kind::tick ? " T " : " S ");
            number(event.now.count());
            if (event.kind == Kind::sample)
            {
                auto const &raw = event.reading;
                text(" ");
                number(raw.poll.count());
                text(" ");
                number(raw.session);
                text(" ");
                number(raw.sequence);
                text(" ");
                number(raw.level.value);
            }
            text(" | ");
            text(reason(step.decision.reason));
            auto const &state = step.decision.state;
            constexpr std::array QUALITIES{" unknown ", " fresh ", " stale "};
            text(QUALITIES[std::to_underlying(state.quality)]);
            text(state.alarm ? "alarm " : "normal ");
            if (state.last)
            {
                number(state.last->level.value);
            }
            else
            {
                text("-");
            }
            return view();
        }

    private:
        void text(std::string_view input) noexcept
        {
            if (input.size() > data_.size() - size_)
            {
                size_ = data_.size();
                return;
            }
            for (char c : input)
            {
                data_[size_++] = c;
            }
        }

        template <std::integral T>
        void number(T n) noexcept
        {
            auto const result = std::to_chars(data_.data() + size_, data_.data() + data_.size(), n);
            size_ = static_cast<std::size_t>(result.ptr - data_.data());
        }

        [[nodiscard]] std::string_view view() const noexcept
        {
            return size_ == data_.size() ? std::string_view{} : std::string_view{data_.data(), size_};
        }

        std::array<char, 192U> data_{};
        std::size_t size_{};
    };
} // namespace monitoring::bench
