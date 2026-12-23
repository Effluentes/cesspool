#pragma once

#include <runtime/actors/messaging/Events.hh>
#include <runtime/actors/messaging/Signals.hh>

#include <concepts>
#include <cstdint>
#include <type_traits>
#include <utility>

#include <qpcpp.hpp>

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
        using EventType = PreferencesEvt;
    };

    template <>
    struct EventTraits<Signals::CONFIG_CHANGED_SIG>
    {
        using EventType = PreferencesEvt;
    };

    template <>
    struct EventTraits<Signals::FAULT_RAISED_SIG>
    {
        using EventType = FaultRaisedEvt;
    };

    template <>
    struct EventTraits<Signals::WIFI_CONNECT_REQ_SIG>
    {
        using EventType = WifiConnectEvt;
    };

    template <>
    struct EventTraits<Signals::WIFI_CREDENTIALS_VERIFIED_SIG>
    {
        using EventType = ProvisionedNetworkEvt;
    };

    template <>
    struct EventTraits<Signals::SERVER_SELECTED_SIG>
    {
        using EventType = ServerSelectedEvt;
    };

    template <>
    struct EventTraits<Signals::WIFI_LINK_LOST_SIG>
    {
        using EventType = WifiLinkLostEvt;
    };

    template <>
    struct EventTraits<Signals::WIFI_VERIFICATION_RESULT_SIG>
    {
        using EventType = WifiVerificationEvt;
    };

    template <>
    struct EventTraits<Signals::PROVISIONING_COMMAND_SIG>
    {
        using EventType = ProvisioningCommandEvt;
    };

    template <>
    struct EventTraits<Signals::PROVISIONING_COMMAND_REJECTED_SIG>
    {
        using EventType = ProvisioningRejectedEvt;
    };

    template <>
    struct EventTraits<Signals::DISPLAY_PROVISIONING_STATUS_SIG>
    {
        using EventType = ProvisioningViewEvt;
    };

    template <>
    struct EventTraits<Signals::CLOUD_RESPONSE_SIG>
    {
        using EventType = CloudResponseEvt;
    };

    template <>
    struct EventTraits<Signals::DISPLAY_DEVICE_CLAIM_SIG>
    {
        using EventType = DeviceClaimEvt;
    };

    template <>
    struct EventTraits<Signals::DISPLAY_INPUT_SIG>
    {
        using EventType = InputEvt;
    };

    template <>
    struct EventTraits<Signals::LEVEL_READING_SIG>
    {
        using EventType = LevelReadingEvt;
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

    // Non-asserting variants for events that originate outside the actor system (radio and
    // network callbacks). Under overload the event is dropped, so a remote peer cannot
    // trigger a queue or pool assertion; receivers must recover through their own timeouts.
    // `margin` is the number of queue slots and pool blocks that must stay free.
    template <Signals Sig>
    requires std::same_as<EventTypeFor<Sig>, QP::QEvt>
    [[nodiscard]] inline bool tryPost(
        QP::QActive &target,
        [[maybe_unused]] void const *sender,
        std::uint_fast16_t margin) noexcept
    {
        QP::QEvt *evt = nullptr;
        Q_NEW_X(evt, QP::QEvt, margin, std::to_underlying(Sig));
        return evt != nullptr && target.POST_X(evt, margin, sender);
    }

    template <Signals Sig, typename Initializer>
    requires(!std::same_as<EventTypeFor<Sig>, QP::QEvt>) &&
            std::invocable<Initializer, EventTypeFor<Sig> &>
    [[nodiscard]] inline bool tryPost(
        QP::QActive &target,
        [[maybe_unused]] void const *sender,
        std::uint_fast16_t margin,
        Initializer &&init) noexcept
    {
        using Evt = EventTypeFor<Sig>;
        static_assert(sizeof(Evt) <= sizeof(LargestEvt), "Event exceeds LargestEvt pool size");
        Evt *evt = nullptr;
        Q_NEW_X(evt, Evt, margin, std::to_underlying(Sig));
        if (evt == nullptr)
        {
            return false;
        }
        std::forward<Initializer>(init)(*evt);
        return target.POST_X(evt, margin, sender);
    }

    template <Signals Sig>
    inline void subscribe(QP::QActive &actor) noexcept
    {
        actor.subscribe(static_cast<::enum_t>(std::to_underlying(Sig)));
    }
} // namespace runtime::actors::bus
