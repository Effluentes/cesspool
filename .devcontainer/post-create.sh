#!/usr/bin/env bash
# Runs once after the dev container is created.
set -euo pipefail

root_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

# The workspace is bind-mounted, so its owner may differ from the container user.
if ! git config --global --get-all safe.directory | grep -Fxq "${root_dir}"; then
    git config --global --add safe.directory "${root_dir}"
fi

# Drop build output configured with a toolchain that this image no longer contains.
cache="${root_dir}/build/CMakeCache.txt"
if [[ -f "${cache}" ]]; then
    toolchain="$(sed -n 's/^CMAKE_CXX_COMPILER_AR:[A-Z]*=//p' "${cache}")"
    if [[ -n "${toolchain}" && ! -x "${toolchain}" ]]; then
        echo "Removing build/: its toolchain is not available in this image (${toolchain})."
        rm -rf "${root_dir}/build"
    fi
fi

# shellcheck disable=SC1091
source "${IDF_PATH:-/opt/esp/idf}/export.sh" > /dev/null
idf.py --version
echo "Dev container ready. Build the firmware with: idf.py build"
