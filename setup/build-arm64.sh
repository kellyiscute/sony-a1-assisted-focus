#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
: "${SONY_SDK_DIR:?Set SONY_SDK_DIR to the private SDK directory}"
python3 setup/arm64-sysroot.py
src=third_party/ncnn-20261020
test -d "$src" || tar xzf "$src.tar.gz" -C third_party
args=(-G Ninja -DCMAKE_TOOLCHAIN_FILE="$PWD/setup/noble.cmake" -DCMAKE_BUILD_TYPE=Release)
prefix="$PWD/build/ncnn-install"
cmake -S "$src" -B build/ncnn-arm "${args[@]}" -DCMAKE_INSTALL_PREFIX="$prefix" \
    -DNCNN_BUILD_TOOLS=OFF -DNCNN_BUILD_EXAMPLES=OFF -DNCNN_BUILD_BENCHMARK=OFF \
    -DNCNN_VULKAN=OFF -DNCNN_OPENMP=ON -DNCNN_ARM82=ON -DNCNN_INT8=OFF
cmake --build build/ncnn-arm -j"${JOBS:-6}" --target install
cmake -S . -B build/arm "${args[@]}" -DNCNN_INSTALL_DIR="$prefix" \
    -DSONY_SDK_DIR="$SONY_SDK_DIR" -DCMAKE_SKIP_RPATH=ON
cmake --build build/arm -j"${JOBS:-6}"
python3 setup/package-arm64.py
