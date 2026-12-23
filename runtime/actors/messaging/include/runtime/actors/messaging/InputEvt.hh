#pragma once

#include <human_machine_interface/input/interface/InputDevice.hh>

#include <qpcpp.hpp>

namespace runtime::actors
{
    struct InputEvt final : QP::QEvt
    {
        human_machine_interface::input::interface::InputEvent input{
            human_machine_interface::input::interface::InputEvent::select};
    };
} // namespace runtime::actors
