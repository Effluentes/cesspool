#pragma once

#include <configuration/rnd_flags/FlagStore.hh>
#include <configuration/rnd_flags/RndFlags.hh> // Generated from rnd_flags.yaml.

namespace configuration::rnd_flags
{
    using DeviceFlags = FlagStore<FLAGS>;

    // Typed access, for example flagValue<FlagId::logLevel>(flags).
    template <FlagId Id>
    [[nodiscard]] constexpr typename FlagTraits<Id>::Type flagValue(DeviceFlags const &flags) noexcept
    {
        return static_cast<typename FlagTraits<Id>::Type>(flags.value(FlagTraits<Id>::INDEX));
    }
} // namespace configuration::rnd_flags
