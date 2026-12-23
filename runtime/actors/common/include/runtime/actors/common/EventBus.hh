#pragma once

#include <concepts>
#include <type_traits>
#include <utility>
#include <qpcpp.hpp>
#include <runtime/actors/common/Events.hh>
#include <runtime/actors/common/Signals.hh>

namespace runtime::actors::bus
{
    template <Signals Sig>
    struct EventTraits
    {
        using EventType = QP::QEvt;
    };

    template <>
    struct EventTraits<Signals::CONFIG_LOADED_SIG>
    {
        using EventType = ConfigurationSettingsEvt;
    };

    template <>
    struct EventTraits<Signals::CONFIG_CHANGED_SIG>
    {
        using EventType = ConfigurationSettingsEvt;
    };

    template <>
    struct EventTraits<Signals::FAULT_RAISED_SIG>
    {
        using EventType = FaultRaisedEvt;
    };

    template <Signals Sig>
    using EventTypeFor = typename EventTraits<Sig>::EventType;

    template <Signals Sig>
    requires std::same_as<EventTypeFor<Sig>, QP::QEvt>
    inline void publish([[maybe_unused]] void const *sender) noexcept
    {
        auto *const evt = Q_NEW(QP::QEvt, std::to_underlying(Sig));
        QP::QF::PUBLISH(evt, sender);
    }

    template <Signals Sig, typename Initializer>
    requires(!std::same_as<EventTypeFor<Sig>, QP::QEvt>) &&
            std::invocable<Initializer, EventTypeFor<Sig> &>
    inline void publish([[maybe_unused]] void const *sender, Initializer &&init) noexcept
    {
        using Evt = EventTypeFor<Sig>;
        static_assert(sizeof(Evt) <= sizeof(LargestEvt), "Event exceeds LargestEvt pool size");
        auto *const evt = Q_NEW(Evt, std::to_underlying(Sig));
        std::forward<Initializer>(init)(*evt);
        QP::QF::PUBLISH(evt, sender);
    }

    template <Signals Sig>
    requires std::same_as<EventTypeFor<Sig>, QP::QEvt>
    inline void post(QP::QActive &target, [[maybe_unused]] void const *sender) noexcept
    {
        auto *const evt = Q_NEW(QP::QEvt, std::to_underlying(Sig));
        target.POST(evt, sender);
    }

    template <Signals Sig, typename Initializer>
    requires(!std::same_as<EventTypeFor<Sig>, QP::QEvt>) &&
            std::invocable<Initializer, EventTypeFor<Sig> &>
    inline void post(QP::QActive &target, [[maybe_unused]] void const *sender, Initializer &&init) noexcept
    {
        using Evt = EventTypeFor<Sig>;
        static_assert(sizeof(Evt) <= sizeof(LargestEvt), "Event exceeds LargestEvt pool size");
        auto *const evt = Q_NEW(Evt, std::to_underlying(Sig));
        std::forward<Initializer>(init)(*evt);
        target.POST(evt, sender);
    }

    template <Signals Sig>
    inline void subscribe(QP::QActive &actor) noexcept
    {
        actor.subscribe(static_cast<::enum_t>(std::to_underlying(Sig)));
    }
} // namespace runtime::actors::bus
