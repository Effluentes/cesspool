#!/usr/bin/env python3
"""Checks that every layer includes only what it may depend on.

packages   pure logic and ports: C++ standard library and other packages
runtime    active objects: packages and QP/C++
platforms  hardware adapters: packages and the vendor SDK, never runtime or QP/C++

A header in packages/<package>/<module>/ also declares only names in <package>::<module>.

Usage: check_architecture.py [<repository root>]
"""

import re
import sys
from pathlib import Path

INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]')
STANDARD_HEADER = re.compile(r"[a-z_]+")
NAMESPACE = re.compile(r"^namespace\s+([\w:]+)", re.MULTILINE)
SOURCES = {".hh", ".cc"}
# renderMessage() needs ssize_t before the stdio.h of ESP-IDF; POSIX, not tied to a platform.
ALLOWED_IN_PACKAGES = {"sys/types.h"}


def included_files(directory):
    for path in sorted(directory.rglob("*")):
        if path.suffix in SOURCES and "tests" not in path.relative_to(directory).parts:
            for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), start=1):
                if match := INCLUDE.match(line):
                    yield path, number, match[1]


def find_violations(root):
    packages = tuple(f"{path.name}/" for path in (root / "packages").iterdir() if path.is_dir())

    def is_portable(header):
        return STANDARD_HEADER.fullmatch(header) or header.startswith(packages)

    rules = {
        "packages": lambda header: is_portable(header) or header in ALLOWED_IN_PACKAGES,
        "runtime": lambda header: is_portable(header) or header.startswith("runtime/") or header == "qpcpp.hpp",
        "platforms": lambda header: not header.startswith(("runtime/", "qpcpp", "qp_", "qf", "qep")),
    }
    for layer, is_allowed in rules.items():
        for path, number, header in included_files(root / layer):
            if not is_allowed(header):
                yield f"{path.relative_to(root)}:{number}: {layer} must not include <{header}>"


def find_misplaced_namespaces(root):
    for path in sorted((root / "packages").glob("*/*/include/**/*.hh")):
        package, module = path.relative_to(root / "packages").parts[:2]
        expected = f"{package}::{module}"
        for name in NAMESPACE.findall(path.read_text(encoding="utf-8")):
            if name != expected and not name.startswith(f"{expected}::"):
                yield f"{path.relative_to(root)}: namespace {name} should be {expected}"


def main():
    root = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[1]
    violations = [*find_violations(root), *find_misplaced_namespaces(root)]
    print("\n".join(violations) or "Layer dependencies are correct.")
    sys.exit(1 if violations else 0)


if __name__ == "__main__":
    main()
