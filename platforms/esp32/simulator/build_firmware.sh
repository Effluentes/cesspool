#!/usr/bin/env bash
# Builds firmware for the Wokwi simulator in build/simulator, separately from device firmware.
# Never flash the result to a real device: it skips Bluetooth pairing.
set -euo pipefail

root_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
build_dir="${root_dir}/build/simulator"

target="esp32c3" # The chip in diagram.json.

# A build directory cannot be switched to another chip.
if ! grep -qs "^IDF_TARGET:[A-Z]*=${target}\$" "${build_dir}/CMakeCache.txt"; then
    rm -rf "${build_dir}"
fi
# Regenerated every time, so changes in the defaults always apply.
rm -f "${build_dir}/sdkconfig"
cd "${root_dir}"
idf.py -B "${build_dir}" \
    -D "IDF_TARGET=${target}" \
    -D "SDKCONFIG=${build_dir}/sdkconfig" \
    -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.simulator" \
    build
