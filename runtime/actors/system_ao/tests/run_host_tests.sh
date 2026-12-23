#!/usr/bin/env bash
set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root_dir="$(cd "${script_dir}/../../../.." && pwd)"
build_dir="${BUILD_DIR:-${root_dir}/build/system-ao-host-tests}"

cmake_args=(
    -S "${script_dir}"
    -B "${build_dir}"
)

if [[ -n "${QP_SOURCE_DIR:-}" ]]; then
    cmake_args+=(-DQP_SOURCE_DIR="${QP_SOURCE_DIR}")
fi

cmake "${cmake_args[@]}"
cmake --build "${build_dir}" --parallel
ctest --test-dir "${build_dir}" --output-on-failure
