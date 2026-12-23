#include <sct/World.hh>

#include <array>
#include <chrono>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <span>
#include <string_view>

namespace
{
    using namespace std::chrono_literals;
    using sct::World;

    // Prints actor logs with virtual timestamps.
    class TimelineSink final
    {
    public:
        void write(observability::logs::LogRecord const &record) noexcept
        {
            std::array<char, 160U> message{};
            (void)observability::logs::renderMessage(record, message);
            print(record.scopeName, message.data());
        }

        void print(std::string_view source, std::string_view message) noexcept
        {
            const auto now = clock != nullptr ? clock->now().count() : 0;
            std::cout << std::setw(8) << now << " ms  " << std::left << std::setw(16) << source
                      << std::right << message << '\n';
        }

        sct::VirtualClock const *clock{nullptr};
    };

    [[nodiscard]] bool provision(World &world, std::string_view password)
    {
        return world.pairPhone() && world.phone.submit(world.wifi.accessPointSsid, password);
    }

    [[nodiscard]] bool reachClaimScreen(World &world)
    {
        return world.runUntil(
            [&world] { return world.display.screen == sct::VirtualDisplay::Screen::deviceClaim; }, 10min);
    }

    [[nodiscard]] bool claimAndConfigure(World &world)
    {
        if (!reachClaimScreen(world) || !world.backend.claim(world.display.secondLine))
        {
            return false;
        }
        world.backend.configure({.language = configuration::settings::Language::polish});
        return world.runUntil(
            [&world]
            { return world.storage.stored->preferences.language == configuration::settings::Language::polish; },
            2min);
    }

    bool happyPath(World &world)
    {
        return provision(world, world.wifi.accessPointPassword) && claimAndConfigure(world);
    }

    bool wrongPassword(World &world)
    {
        if (!provision(world, "wrong-password"))
        {
            return false;
        }
        world.run(10s);
        return world.phone.submit(world.wifi.accessPointSsid, world.wifi.accessPointPassword) &&
               claimAndConfigure(world);
    }

    bool bluetoothDrop(World &world)
    {
        if (!provision(world, world.wifi.accessPointPassword))
        {
            return false;
        }
        world.run(500ms);
        world.phone.drop();
        return claimAndConfigure(world);
    }

    bool serverOutage(World &world)
    {
        world.backend.online = false;
        if (!provision(world, world.wifi.accessPointPassword))
        {
            return false;
        }
        world.run(2min);
        world.backend.online = true;
        return claimAndConfigure(world);
    }

    bool corruptedResponses(World &world)
    {
        world.backend.corruptResponses = true;
        if (!provision(world, world.wifi.accessPointPassword))
        {
            return false;
        }
        world.run(30s);
        world.backend.corruptResponses = false;
        return claimAndConfigure(world);
    }

    struct Scenario
    {
        std::string_view name;
        std::string_view description;
        bool (*run)(World &);
    };

    constexpr std::array SCENARIOS{
        Scenario{"happy-path", "Pair, send Wi-Fi, claim the device, receive configuration", &happyPath},
        Scenario{"wrong-password", "First password is wrong, the second one works", &wrongPassword},
        Scenario{"bluetooth-drop", "Phone disappears while Wi-Fi connects", &bluetoothDrop},
        Scenario{"server-outage", "Server is down for two minutes", &serverOutage},
        Scenario{"corrupted-response", "Server responses fail the CRC check", &corruptedResponses}};

    void printUsage()
    {
        std::cout << "Usage: first_configuration_scenarios <scenario>\n\n";
        for (auto const &scenario : SCENARIOS)
        {
            std::cout << "  " << std::left << std::setw(20) << scenario.name << std::right
                      << scenario.description << '\n';
        }
    }
} // namespace

int main(int argc, char **argv)
{
    const std::span arguments{argv, static_cast<std::size_t>(argc)};
    if (arguments.size() != 2U)
    {
        printUsage();
        return EXIT_FAILURE;
    }

    const std::string_view requested{arguments[1U]};
    for (auto const &scenario : SCENARIOS)
    {
        if (scenario.name != requested)
        {
            continue;
        }

        TimelineSink sink{};
        World world{std::nullopt, observability::logs::LogEmitter::bind(sink)};
        sink.clock = &world.clock;
        world.display.onChange = [&world, &sink]
        {
            sink.print(
                "[screen]",
                world.display.title + " | " + world.display.firstLine + " | " + world.display.secondLine);
        };

        const bool passed = scenario.run(world);
        std::cout << (passed ? "\nRESULT: configured\n" : "\nRESULT: scenario failed\n");
        return passed ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    printUsage();
    return EXIT_FAILURE;
}
