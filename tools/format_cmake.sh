#!/usr/bin/env bash
# Formats all CMake files of the project. Needs cmake-format: pip install cmakelang
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")/.."
git ls-files -z --cached --others --exclude-standard -- '*CMakeLists.txt' '*.cmake' ':!managed_components' |
    xargs -0 -r ls -d 2>/dev/null |
    xargs -r -d '\n' cmake-format --config-files .cmake-format -i
