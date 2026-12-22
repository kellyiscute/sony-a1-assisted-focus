#!/bin/bash
# 05_build.sh — 在 chroot 里运行：从仓库自带的 ncnn 源码编译 ncnn，再编译本项目并跑测试
#   用法：bash setup/05_build.sh   （在仓库根目录或任意位置）
set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
JOBS="${JOBS:-6}"
NCNN_VER=20261020
cd "$ROOT/third_party"
if [ ! -f ncnn-install/lib/cmake/ncnn/ncnnConfig.cmake ]; then
    [ -d ncnn-$NCNN_VER ] || tar -xzf ncnn-$NCNN_VER.tar.gz
    cmake -S ncnn-$NCNN_VER -B ncnn-build -DCMAKE_BUILD_TYPE=Release \
        -DNCNN_VULKAN=OFF -DNCNN_BUILD_TOOLS=OFF -DNCNN_BUILD_EXAMPLES=OFF \
        -DNCNN_BUILD_BENCHMARK=OFF -DNCNN_BUILD_TESTS=OFF -DNCNN_SHARED_LIB=OFF \
        -DNCNN_OPENMP=ON -DNCNN_ARM82=ON -DNCNN_ARM82DOT=ON -DNCNN_ARM84BF16=ON -DNCNN_ARM84I8MM=ON \
        -DCMAKE_INSTALL_PREFIX="$ROOT/third_party/ncnn-install"
    cmake --build ncnn-build -j"$JOBS"
    cmake --install ncnn-build
fi
cd "$ROOT"
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release ${SONY_SDK_DIR:+-DSONY_SDK_DIR="$SONY_SDK_DIR"}
cmake --build build -j"$JOBS"
./build/test_tracker
./build/af_assist_stub | tail -1
echo "离线检测示例：./build/detect_jpeg -t 4 -o /tmp 某目录/*.jpg"
