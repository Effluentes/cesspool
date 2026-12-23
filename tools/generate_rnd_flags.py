#!/usr/bin/env python3
"""Generates the C++ definition of R&D flags from rnd_flags.yaml.

Usage: generate_rnd_flags.py <rnd_flags.yaml> <output.hh>
"""

import re
import sys
from pathlib import Path

try:
    import yaml
except ImportError:
    sys.exit("generate_rnd_flags.py needs PyYAML: use the ESP-IDF Python or run 'pip install pyyaml'")

NAME = re.compile(r"[a-z][a-z0-9]*(_[a-z0-9]+)*")
DURATION = re.compile(r"([1-9][0-9]*)([smh])")
UNIT_SECONDS = {"s": 1, "m": 60, "h": 3600}
MAX_LIFETIME_SECONDS = 18 * 3600  # The wire format has 16 bits for seconds.
MAX_FLAGS = 16  # FlagOverrides::CAPACITY
FLAG_KEYS = {"id", "type", "default", "expires_after", "description"}
RESERVED = {"bool", "default", "delete", "new", "register", "switch", "true", "false"}


class UniqueKeyLoader(yaml.SafeLoader):
    """YAML silently keeps the last duplicate; here a duplicate is an error."""

    def construct_mapping(self, node, deep=False):
        keys = [self.construct_object(key, deep=deep) for key, _ in node.value]
        for key in keys:
            require(keys.count(key) == 1, f"'{key}' is defined twice")
        return super().construct_mapping(node, deep)


def require(condition, message):
    if not condition:
        raise ValueError(message)


def is_byte(value):
    return isinstance(value, int) and not isinstance(value, bool) and 0 <= value <= 255


def check_name(name):
    require(isinstance(name, str) and NAME.fullmatch(name), f"'{name}' must be lower_snake_case")
    require(name not in RESERVED, f"'{name}' is a reserved word")


def parse_lifetime(flag, value):
    if value == "never":
        return 0
    match = DURATION.fullmatch(str(value))
    require(match, f"{flag}: expires_after must be 'never' or a duration such as 30m or 1h")
    seconds = int(match[1]) * UNIT_SECONDS[match[2]]
    require(seconds <= MAX_LIFETIME_SECONDS, f"{flag}: expires_after must not exceed 18h")
    return seconds


def parse(document):
    require(isinstance(document, dict) and set(document) == {"types", "flags", "pins"},
            "expected exactly three sections: types, flags and pins")
    types = document["types"] or {}
    require(isinstance(types, dict), "types must be a mapping")
    for name, values in types.items():
        check_name(name)
        require(isinstance(values, dict) and values, f"type {name} has no values")
        for label, number in values.items():
            check_name(label)
            require(is_byte(number), f"{name}.{label} must be a number from 0 to 255")
        require(len(set(values.values())) == len(values), f"type {name} uses a number twice")

    require(isinstance(document["flags"], dict) and document["flags"], "no flags defined")
    flags = []
    for name, flag in document["flags"].items():
        check_name(name)
        require(isinstance(flag, dict) and set(flag) == FLAG_KEYS,
                f"{name} needs exactly these keys: {', '.join(sorted(FLAG_KEYS))}")
        require(is_byte(flag["id"]) and flag["id"] > 0, f"{name}: id must be from 1 to 255")
        if flag["type"] == "bool":
            require(isinstance(flag["default"], bool), f"{name}: default must be true or false")
            default = int(flag["default"])
        else:
            require(flag["type"] in types, f"{name}: unknown type '{flag['type']}'")
            require(flag["default"] in types[flag["type"]],
                    f"{name}: '{flag['default']}' is not a value of {flag['type']}")
            default = types[flag["type"]][flag["default"]]
        flags.append({"name": name, "id": flag["id"], "type": flag["type"], "default": default,
                      "lifetime": parse_lifetime(name, flag["expires_after"]),
                      "description": " ".join(str(flag["description"]).split())})
    require(len({flag["id"] for flag in flags}) == len(flags), "two flags share an id")
    require(len(flags) <= MAX_FLAGS, f"at most {MAX_FLAGS} flags are supported")
    return types, flags


def pascal(name):
    return "".join(part.capitalize() for part in name.split("_"))


def camel(name):
    text = pascal(name)
    return text[0].lower() + text[1:]


def render(types, flags):
    out = ["// Generated from rnd_flags.yaml by tools/generate_rnd_flags.py. Do not edit.",
           "#pragma once", "",
           "#include <configuration/rnd_flags/FlagDefinition.hh>", "",
           "#include <array>", "#include <chrono>", "#include <cstddef>", "#include <cstdint>", "",
           "namespace configuration::rnd_flags", "{"]
    for name, values in types.items():
        out += [f"    enum class {pascal(name)} : std::uint8_t", "    {"]
        out += [f"        {camel(label)} = {number}," for label, number in values.items()]
        out += ["    };", ""]
    out += ["    enum class FlagId : std::uint8_t", "    {"]
    for flag in flags:
        out += [f"        // {flag['description']}", f"        {camel(flag['name'])} = {flag['id']},"]
    out += ["    };", "", "    template <FlagId Id>", "    struct FlagTraits;", ""]
    for index, flag in enumerate(flags):
        cpp_type = "bool" if flag["type"] == "bool" else pascal(flag["type"])
        out += ["    template <>", f"    struct FlagTraits<FlagId::{camel(flag['name'])}>", "    {",
                f"        using Type = {cpp_type};",
                f"        static constexpr std::size_t INDEX = {index}U;", "    };", ""]
    out += ["    namespace detail", "    {",
            "        inline constexpr std::array<std::uint8_t, 2U> BOOL_VALUES{0U, 1U};"]
    for name, values in types.items():
        numbers = ", ".join(f"{number}U" for number in values.values())
        out.append(f"        inline constexpr std::array<std::uint8_t, {len(values)}U> "
                   f"{name.upper()}_VALUES{{{numbers}}};")
    out += ["    } // namespace detail", "",
            f"    inline constexpr std::array<FlagDefinition, {len(flags)}U> FLAGS{{"]
    for flag in flags:
        out += ["        FlagDefinition{", f"            .id = {flag['id']}U,",
                f"            .name = \"{flag['name']}\",",
                f"            .defaultValue = {flag['default']}U,",
                f"            .allowedValues = detail::{flag['type'].upper()}_VALUES,",
                f"            .expiresAfter = std::chrono::seconds{{{flag['lifetime']}}}}},"]
    out[-1] = out[-1][:-1] + "};"
    out += ["} // namespace configuration::rnd_flags", ""]
    return "\n".join(out)


def generate(usage, convert, *names):
    """Writes convert(<content of the YAML file>, *<further arguments>) to the output file.

    The command line is <YAML file> <output file>, followed by one argument for each of names.
    """
    if len(sys.argv) != 3 + len(names):
        sys.exit(usage)
    source, output = Path(sys.argv[1]), Path(sys.argv[2])
    try:
        document = yaml.load(source.read_text(encoding="utf-8"), Loader=UniqueKeyLoader)
        text = convert(document, *sys.argv[3:])
    except (ValueError, yaml.YAMLError) as error:
        sys.exit(f"{source}: {error}")
    # An unchanged file keeps its timestamp, so nothing is rebuilt.
    if not output.exists() or output.read_text(encoding="utf-8") != text:
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(text, encoding="utf-8")


if __name__ == "__main__":
    generate(__doc__, lambda document: render(*parse(document)))
