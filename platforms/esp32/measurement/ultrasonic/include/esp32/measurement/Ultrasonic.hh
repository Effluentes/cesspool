#pragma once

#include <cstdint>
#include <optional>

namespace esp32::measurement
{
    // HC-SR04, dry bench only. Polling belongs exclusively to the standalone slave task.
    class Ultrasonic final
    {
    public:
        [[nodiscard]] bool init() const noexcept;
        [[nodiscard]] std::optional<std::uint32_t> measure() noexcept;

    private:
        std::int64_t nextTriggerUs_{0};
    };
} // namespace esp32::measurement
