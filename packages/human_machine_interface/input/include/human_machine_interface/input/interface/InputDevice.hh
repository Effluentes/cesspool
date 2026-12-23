#pragma once

#include <cstdint>
#include <expected>

namespace human_machine_interface::interface
{
    enum class InputEvent : std::uint8_t
    {
        next,
        previous,
        select,
        back,
        home
    };

    enum class InputError : std::uint8_t
    {
        initializationFailed
    };

    // Called from a task of the adapter, never from an interrupt; must not block.
    class InputListener
    {
    public:
        virtual ~InputListener() = default;

        virtual void onInput(InputEvent event) noexcept = 0;
    };

    // Buttons and knobs. Every press or step is reported once, already debounced.
    class InputDevice
    {
    public:
        virtual ~InputDevice() = default;

        // Must be called before start().
        virtual void setListener(InputListener &listener) noexcept = 0;
        [[nodiscard]] virtual std::expected<void, InputError> start() noexcept = 0;
    };
} // namespace human_machine_interface::interface
