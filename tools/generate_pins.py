#!/usr/bin/env python3
"""Generates the C++ constants of the pins of one chip from the section "pins" of rnd_flags.yaml.

Usage: generate_pins.py <rnd_flags.yaml> <output.hh> <chip, for example esp32c3>
"""

import sys

sys.dont_write_bytecode = True  # The import below must not leave files in the source tree.

from generate_rnd_flags import check_name, generate, require

# GPIO numbers of each chip, and those that belong to the flash memory.
GPIOS = {
    "esp32": set(range(40)) - {20, 24, 28, 29, 30, 31},
    "esp32c3": set(range(22)),
}
FLASH_GPIOS = {
    "esp32": set(range(6, 12)),
    "esp32c3": set(range(11, 18)),
}


def parse_chip(chip, devices):
    require(chip in GPIOS, f"pins: unknown chip '{chip}', expected one of: {', '.join(GPIOS)}")
    require(isinstance(devices, dict) and devices, f"pins: {chip} has no devices")
    pins = {}
    for device, signals in devices.items():
        check_name(device)
        require(isinstance(signals, dict) and signals, f"{chip}: {device} has no signals")
        for signal, number in signals.items():
            check_name(signal)
            name = f"{device}.{signal}"
            require(type(number) is int and number in GPIOS[chip],
                    f"{chip}: {name}: '{number}' is not a GPIO of this chip")
            require(number not in FLASH_GPIOS[chip],
                    f"{chip}: {name}: GPIO{number} belongs to the flash memory")
            for other, used in pins.items():
                require(used != number, f"{chip}: {name}: GPIO{number} is already used by {other}")
            pins[name] = number
    return pins


def parse(document):
    require(isinstance(document, dict) and isinstance(document.get("pins"), dict), "no pins defined")
    return {chip: parse_chip(chip, devices) for chip, devices in document["pins"].items()}


def render(boards, chip):
    require(chip in boards, f"pins: nothing defined for the chip {chip}")
    out = [f"// Generated from rnd_flags.yaml by tools/generate_pins.py for {chip}. Do not edit.",
           "#pragma once", "", "#include <driver/gpio.h>", "", "namespace esp32::board", "{"]
    for name, number in boards[chip].items():
        constant = name.replace(".", "_").upper()
        out.append(f"    inline constexpr gpio_num_t {constant}_PIN = GPIO_NUM_{number};")
    out += ["} // namespace esp32::board", ""]
    return "\n".join(out)


if __name__ == "__main__":
    generate(__doc__, lambda document, chip: render(parse(document), chip), "chip")
