#include <foundation/core/LibraryFeatures.hh>
#include <monitoring/bench/BenchText.hh>
#include <posix/BenchSerial.hh>

#include <array>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string_view>

namespace
{
    using namespace monitoring::level;
    namespace bench = monitoring::bench;

    class Master final
    {
    public:
        [[nodiscard]] std::string_view process(Input event)
        {
            auto const &step = history_.apply(event);
            auto const other = decide(shadow_, event, SHADOW);
            shadow_ = other.state;
            if (!different_ && step.decision != other)
            {
                different_ = true;
                std::cerr << "First policy difference at #" << step.index << " (" << event.now.count()
                          << " ms): V1 " << bench::reason(step.decision.reason)
                          << ", V2 " << bench::reason(other.reason) << '\n';
            }
            return output_.trace(step);
        }

    private:
        Recorder<64U> history_{};
        State shadow_{};
        bool different_{};
        bench::Line output_{};
    };

    bool replay(std::istream &source, bool verify)
    {
        Master master;
        std::array<char, 256U> buffer{};
        std::size_t number{};
        while (source.getline(buffer.data(), buffer.size()))
        {
            ++number;
            auto const length = static_cast<std::size_t>(source.gcount()) - (source.eof() ? 0U : 1U);
            std::string_view line{buffer.data(), length};
            if (line.ends_with('\r'))
            {
                line.remove_suffix(1U);
            }
            auto input = line;
            if (verify)
            {
                auto const index = line.find(' ');
                auto const start = index == line.npos ? line.npos : line.find(' ', index + 1U);
                auto const stop = line.find(" | ");
                if (start == line.npos || stop == line.npos || stop <= start)
                {
                    std::cerr << "Missing trace fields at line " << number << '\n';
                    return false;
                }
                input = line.substr(start + 1U, stop - start - 1U);
            }
            auto const event = bench::FrameReader{input}.input();
            if (!event)
            {
                std::cerr << "Invalid input at line " << number << '\n';
                return false;
            }
            auto const trace = master.process(*event);
            if (verify && trace != line)
            {
                std::cerr << "Trace mismatch at line " << number << "; expected: " << trace << '\n';
                return false;
            }
            std::cout << trace << '\n';
        }
        return number != 0U && source.eof() && !source.bad() && std::cout.good();
    }

    bool live(char const *path)
    {
        posix::BenchSerial serial{path};
        if (!serial.init())
        {
            return false;
        }
        Master master;
        bench::Line request;
        auto const now = []
        {
            return std::chrono::duration_cast<Time>(std::chrono::steady_clock::now().time_since_epoch());
        };
        Time due{};
        while (std::cout.good())
        {
            auto const time = now();
            if (time >= due)
            {
                if (!serial.send(request.poll(time)))
                {
                    return false;
                }
                std::cout << master.process({Kind::poll, time}) << std::endl;
                due = time + std::chrono::seconds{1};
            }
            if (!serial.receive([&](std::string_view line)
                {
                    if (auto const sample = bench::response(line))
                    {
                        std::cout << master.process({Kind::sample, now(), *sample}) << std::endl;
                    }
                    else
                    {
                        std::cerr << "Malformed UART response\n";
                    }
                }))
            {
                return false;
            }
        }
        return false;
    }
} // namespace

int main(int argc, char **argv)
{
    if (argc == 2 && std::string_view{argv[1]} == "--features")
    {
        auto const &features = foundation::core::LIBRARY_FEATURES;
        std::cout << "expected=" << features.expected << " mdspan=" << features.mdspan
                  << " inplace_vector=" << features.inplaceVector << " start_lifetime_as=" << features.startLifetime
                  << " reflection=" << features.reflection << '\n';
        return EXIT_SUCCESS;
    }
    if (argc == 3 && std::string_view{argv[1]} == "--serial")
    {
        if (!live(argv[2]))
        {
            std::cerr << "Serial session failed\n";
            return EXIT_FAILURE;
        }
        return EXIT_SUCCESS;
    }
    bool const verify = argc == 3 && std::string_view{argv[1]} == "--verify";
    if (argc == 3 && (verify || std::string_view{argv[1]} == "--replay"))
    {
        std::ifstream file{argv[2]};
        return replay(file, verify) ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    std::cerr << "Usage: master_linux --features | --replay INPUT | --verify TRACE | --serial DEVICE\n";
    return EXIT_FAILURE;
}
