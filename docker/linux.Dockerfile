# Linux build environment: REverb's tilgen image (Debian 12, GCC 12, X11 dev
# headers) plus CMake and Ninja. Build the base first:
#   docker build -t reverb-tilgen ~/Desktop/reverb/tools/tilgen
# tools/build-linux.sh does both.
ARG BASE=reverb-tilgen
FROM ${BASE}

RUN apt-get update \
        && apt-get install -y --no-install-recommends cmake ninja-build file binutils \
        && rm -rf /var/lib/apt/lists/*

WORKDIR /work
