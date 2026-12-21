#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
ndk="${ANDROID_HOME:?Set ANDROID_HOME}/ndk/28.2.13676358"
work="$PWD/build/gpu"
mkdir -p "$work"
fetch() {
    test -f "$work/$1" || curl -fSL --retry 2 "$2" -o "$work/$1"
    echo "$3  $work/$1" | sha256sum -c -
}
fetch glslang.tar.gz https://codeload.github.com/nihui/glslang/tar.gz/780b6a209132dc74e99458f62ebe5fa7e57c41cf \
    9c80e985ae0ea5c7b6a0d59b99de3058ba170fcc0589a913023d12c3473a3617
fetch turbo.tgz https://codeload.github.com/libjpeg-turbo/libjpeg-turbo/tar.gz/refs/tags/3.1.2 \
    560f6338b547544c4f9721b18d8b87685d433ec78b3c644c70d77adad22c55e6
tar xzf third_party/ncnn-20261020.tar.gz -C "$work"
tar xzf "$work/glslang.tar.gz" -C "$work/ncnn-20261020/glslang" --strip-components=1
tar xzf "$work/turbo.tgz" -C "$work"
args=(-G Ninja -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake"
      -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-31 -DCMAKE_BUILD_TYPE=Release
      -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_POSITION_INDEPENDENT_CODE=ON)
cmake -S "$work/libjpeg-turbo-3.1.2" -B "$work/turbo" "${args[@]}" -DENABLE_SHARED=OFF
cmake --build "$work/turbo" --target turbojpeg-static -j"${JOBS:-6}"
cmake -S "$work/ncnn-20261020" -B "$work/ncnn" "${args[@]}" -DNCNN_VERSION=20261020 \
    -DNCNN_BUILD_BENCHMARK=OFF -DNCNN_VULKAN=ON -DNCNN_INT8=OFF -DNCNN_OPENMP=ON \
    -DCMAKE_INSTALL_PREFIX="$work/install"
cmake --build "$work/ncnn" --target install -j"${JOBS:-6}"
mkdir -p build/mobile/assets/licenses
cp "$work/ncnn-20261020/glslang/LICENSE.txt" build/mobile/assets/licenses/glslang.txt
cp "$work/libjpeg-turbo-3.1.2"/{LICENSE.md,README.ijg} build/mobile/assets/licenses/
