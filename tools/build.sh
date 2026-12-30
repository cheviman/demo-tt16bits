#!/bin/sh
# Builds the disc with the Janus of JANUS.
set -e
cd "$(dirname "$0")/.."
[ -f build/build.ninja ] || cmake -S . -B build -G Ninja --toolchain "${JANUS:?the folder of the Janus SDK}/share/janus/cmake/sh2eb-elf.cmake" -DCMAKE_BUILD_TYPE=Release
cmake --build build
