#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
build_dir="${1:-${repo_root}/build/linux}"
jobs="${JOBS:-4}"

cmake -S "${repo_root}/server" -B "${build_dir}" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release
cmake --build "${build_dir}" --parallel "${jobs}"
