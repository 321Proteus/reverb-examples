#!/usr/bin/env bash
# Builds the Linux x86_64 plugins into build/linux/out inside Docker.
#
# Environment:
#   REVERB_DIR   REverb checkout whose tools/tilgen/Dockerfile is the base image
#                (~/Desktop/reverb)
#   RVX_SDKS     SDK directory, mounted read-only at /sdks (~/Downloads/rv_sdks)
#   RVX_IMAGE    image name (reverb-examples-linux)
#   RVX_BUILD    build directory, relative to the repo (build/linux)
#   RVX_TARGETS  targets to build, space separated (all)
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
REVERB="${REVERB_DIR:-$HOME/Desktop/reverb}"
SDKS="${RVX_SDKS:-$HOME/Downloads/rv_sdks}"
IMAGE="${RVX_IMAGE:-reverb-examples-linux}"
BUILD="${RVX_BUILD:-build/linux}"
TARGETS="${RVX_TARGETS:+--target $RVX_TARGETS}"

docker image inspect reverb-tilgen >/dev/null 2>&1 ||
    docker build --platform linux/amd64 -t reverb-tilgen "$REVERB/tools/tilgen"
docker build --platform linux/amd64 -q -t "$IMAGE" -f "$HERE/docker/linux.Dockerfile" "$HERE/docker" >/dev/null

opts=(--rm --platform linux/amd64 --user "$(id -u):$(id -g)")
[ -t 1 ] && opts+=(-t)
exec docker run "${opts[@]}" -v "$HERE:/work" -v "$SDKS:/sdks:ro" "$IMAGE" bash -c '
    set -e
    cmake -G Ninja -S /work -B /work/'"$BUILD"' -DCMAKE_BUILD_TYPE=Release -DRVX_SDK_ROOT=/sdks '"$*"'
    cmake --build /work/'"$BUILD $TARGETS"
