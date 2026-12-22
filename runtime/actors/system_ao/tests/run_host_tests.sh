#!/usr/bin/env bash
set -euo pipefail

root_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
qp_dir="${QP_SOURCE_DIR:-${root_dir}/build/_deps/qpcpp-src}"
build_dir="${BUILD_DIR:-${root_dir}/build/system-ao-host-tests}"
cxx="${CXX:-c++}"
expected_qp_commit="435131fdb5ffe5cb383aa16b5cf596a1b462167a"

if [[ ! -f "${qp_dir}/ports/posix/qf_port.cpp" ]]; then
    printf 'QP source tree not found at %s; run idf.py build first or set QP_SOURCE_DIR\n' "${qp_dir}" >&2
    exit 2
fi

actual_qp_commit="$(git -C "${qp_dir}" rev-parse HEAD)"
if [[ "${actual_qp_commit}" != "${expected_qp_commit}" ]]; then
    printf 'Expected QP commit %s, found %s at %s\n' \
        "${expected_qp_commit}" "${actual_qp_commit}" "${qp_dir}" >&2
    exit 2
fi

mkdir -p "${build_dir}/objects"

qp_includes=(
    -isystem "${qp_dir}/include"
    -isystem "${qp_dir}/src"
    -isystem "${qp_dir}/ports/posix"
)

qp_sources=(
    "${qp_dir}/src/qf/qep_hsm.cpp"
    "${qp_dir}/src/qf/qep_msm.cpp"
    "${qp_dir}/src/qf/qf_act.cpp"
    "${qp_dir}/src/qf/qf_actq.cpp"
    "${qp_dir}/src/qf/qf_defer.cpp"
    "${qp_dir}/src/qf/qf_dyn.cpp"
    "${qp_dir}/src/qf/qf_mem.cpp"
    "${qp_dir}/src/qf/qf_ps.cpp"
    "${qp_dir}/src/qf/qf_qact.cpp"
    "${qp_dir}/src/qf/qf_qeq.cpp"
    "${qp_dir}/src/qf/qf_qmact.cpp"
    "${qp_dir}/src/qf/qf_time.cpp"
    "${qp_dir}/ports/posix/qf_port.cpp"
)

qp_objects=()
for source in "${qp_sources[@]}"; do
    object="${build_dir}/objects/$(basename "${source}").o"
    "${cxx}" -std=c++23 -pthread "${qp_includes[@]}" -c "${source}" -o "${object}"
    qp_objects+=("${object}")
done

project_includes=(
    -I "${root_dir}/runtime/actors/system_ao/include"
    -I "${root_dir}/runtime/actors/display_ao/include"
    -I "${root_dir}/runtime/actors/common/include"
    -I "${root_dir}/packages/configuration/configuration/include"
    -I "${root_dir}/packages/human_machine_interface/display/include"
)

"${cxx}" -std=c++23 -pthread -Wall -Wextra -Wpedantic -Werror \
    "${qp_includes[@]}" "${project_includes[@]}" \
    -c "${root_dir}/runtime/actors/display_ao/src/DisplayAO.cc" \
    -o "${build_dir}/objects/DisplayAO.cc.o"

"${cxx}" -std=c++23 -pthread -Wall -Wextra -Wpedantic -Werror \
    "${qp_includes[@]}" "${project_includes[@]}" \
    -c "${root_dir}/runtime/actors/system_ao/src/SystemAO.cc" \
    -o "${build_dir}/objects/SystemAO.cc.o"

"${cxx}" -std=c++23 -pthread -Wall -Wextra -Wpedantic -Werror \
    "${qp_includes[@]}" "${project_includes[@]}" \
    -c "${root_dir}/runtime/actors/system_ao/tests/SystemAOHostTests.cc" \
    -o "${build_dir}/objects/SystemAOHostTests.cc.o"

"${cxx}" -pthread "${qp_objects[@]}" \
    "${build_dir}/objects/DisplayAO.cc.o" \
    "${build_dir}/objects/SystemAO.cc.o" \
    "${build_dir}/objects/SystemAOHostTests.cc.o" \
    -o "${build_dir}/SystemAOHostTests"

status=0
for test_name in valid startup-load missing read-error faulted-reset retry configuration-update configuration-write-error retry-limit stable-reset; do
    if ! "${build_dir}/SystemAOHostTests" "${test_name}"; then
        status=1
    fi
done
exit "${status}"
