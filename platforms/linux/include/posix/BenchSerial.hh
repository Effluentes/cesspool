#pragma once

#include <array>
#include <cerrno>
#include <cstddef>
#include <string_view>

#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>

namespace posix
{
    class BenchSerial final
    {
    public:
        explicit BenchSerial(char const *path) : fd_(::open(path, O_RDWR | O_NOCTTY | O_CLOEXEC)) {}
        BenchSerial(BenchSerial const &) = delete;
        BenchSerial &operator=(BenchSerial const &) = delete;
        ~BenchSerial()
        {
            if (fd_ >= 0)
            {
                if (configured_)
                {
                    (void)::tcsetattr(fd_, TCSANOW, &original_);
                }
                (void)::close(fd_);
            }
        }

        [[nodiscard]] bool init() noexcept
        {
            if (fd_ < 0 || ::tcgetattr(fd_, &original_) != 0)
            {
                return false;
            }
            auto settings = original_;
            ::cfmakeraw(&settings);
            settings.c_cflag &= ~(CRTSCTS | CSTOPB);
            settings.c_cflag |= CLOCAL | CREAD;
            configured_ = ::cfsetspeed(&settings, B115200) == 0 && ::tcsetattr(fd_, TCSAFLUSH, &settings) == 0;
            return configured_;
        }

        [[nodiscard]] bool send(std::string_view line) const noexcept
        {
            return !line.empty() && writeAll(line) && writeAll("\n");
        }

        template <typename OnLine>
        [[nodiscard]] bool receive(OnLine onLine) noexcept
        {
            pollfd pending{fd_, POLLIN, 0};
            auto const ready = ::poll(&pending, 1U, 20);
            if (ready <= 0)
            {
                return ready == 0 || errno == EINTR;
            }
            std::array<char, 128U> bytes{};
            auto const count = ::read(fd_, bytes.data(), bytes.size());
            if (count <= 0)
            {
                return count < 0 && errno == EINTR;
            }
            for (std::size_t i = 0U; i < static_cast<std::size_t>(count); ++i)
            {
                if (bytes[i] == '\n')
                {
                    if (size_ < buffer_.size())
                    {
                        auto const length = size_ != 0U && buffer_[size_ - 1U] == '\r' ? size_ - 1U : size_;
                        onLine(std::string_view{buffer_.data(), length});
                    }
                    size_ = 0U;
                }
                else if (size_ < buffer_.size())
                {
                    buffer_[size_++] = bytes[i];
                }
            }
            return true;
        }

    private:
        [[nodiscard]] bool writeAll(std::string_view bytes) const noexcept
        {
            while (!bytes.empty())
            {
                auto const count = ::write(fd_, bytes.data(), bytes.size());
                if (count < 0 && errno == EINTR)
                {
                    continue;
                }
                if (count <= 0)
                {
                    return false;
                }
                bytes.remove_prefix(static_cast<std::size_t>(count));
            }
            return true;
        }

        int fd_;
        termios original_{};
        bool configured_{};
        std::array<char, 96U> buffer_{};
        std::size_t size_{};
    };
} // namespace posix
