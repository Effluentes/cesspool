#!/usr/bin/env bash
# Usage: run_sandbox.sh            build and run all sandbox tests
#        run_sandbox.sh <scenario> build and print the timeline of one scenario
set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root_dir="$(cd "${script_dir}/../.." && pwd)"
build_dir="${BUILD_DIR:-${root_dir}/build/first-configuration-sandbox}"

cmake -S "${script_dir}" -B "${build_dir}"
cmake --build "${build_dir}" --parallel

if [[ $# -eq 0 ]]; then
    ctest --test-dir "${build_dir}" --output-on-failure
else
    "${build_dir}/first_configuration_sandbox" "$1"
fi
