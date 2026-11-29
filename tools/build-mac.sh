#!/usr/bin/env bash
# Builds the macOS universal (x86_64 + arm64) plugins into build/mac/out.
#   RVX_BUILD    build directory (build/mac)
#   RVX_TARGETS  targets to build, space separated (all)
set -euo pipefail
cd "$(dirname "$0")/.."
cmake -G Ninja -S . -B "${RVX_BUILD:-build/mac}" -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_COMPILER=/usr/bin/clang -DCMAKE_CXX_COMPILER=/usr/bin/clang++ \
    -DCMAKE_OBJCXX_COMPILER=/usr/bin/clang++ "$@"
cmake --build "${RVX_BUILD:-build/mac}" ${RVX_TARGETS:+--target $RVX_TARGETS}
