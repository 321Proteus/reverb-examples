#!/usr/bin/env bash
# Cross-builds the Windows x64 plugins into build/win/out with clang-cl, lld-link
# and an xwin splat (XWIN_DIR, default ~/xwin).
#   RVX_BUILD    build directory (build/win)
#   RVX_TARGETS  targets to build, space separated (all)
set -euo pipefail
cd "$(dirname "$0")/.."
cmake -G Ninja -S . -B "${RVX_BUILD:-build/win}" -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/windows-x64-xwin.cmake \
    -DXWIN_DIR="${XWIN_DIR:-$HOME/xwin}" "$@"
cmake --build "${RVX_BUILD:-build/win}" ${RVX_TARGETS:+--target $RVX_TARGETS}
