cmake_minimum_required(VERSION 3.16)
project(af_assist CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# ncnn：由 setup/05_build_ncnn.sh 装到 third_party/ncnn-install
set(NCNN_INSTALL_DIR "${CMAKE_SOURCE_DIR}/third_party/ncnn-install" CACHE PATH "ncnn 安装目录")
find_package(ncnn REQUIRED PATHS "${NCNN_INSTALL_DIR}/lib/cmake/ncnn" NO_DEFAULT_PATH)

find_package(PkgConfig REQUIRED)
pkg_check_modules(TURBOJPEG REQUIRED IMPORTED_TARGET libturbojpeg)

add_library(af_detector STATIC src/ncnn_detector.cpp)
target_include_directories(af_detector PUBLIC src)
target_link_libraries(af_detector PUBLIC ncnn PkgConfig::TURBOJPEG)

# 离线检测工具
add_executable(detect_jpeg tools/detect_jpeg.cpp)
target_link_libraries(detect_jpeg af_detector)

# 逻辑测试（不需要相机和模型）
add_executable(af_assist_stub src/af_assist.cpp)
target_compile_definitions(af_assist_stub PRIVATE STUB)
target_include_directories(af_assist_stub PRIVATE src)
add_executable(test_tracker tests/test_tracker.cpp)
target_include_directories(test_tracker PRIVATE src)

# 主程序（SonyCamera 写好之前只能编译，运行会提示未实现）
add_executable(af_assist src/af_assist.cpp)
target_link_libraries(af_assist af_detector)

# 索尼 Camera Remote SDK：手机端核实 SDK 后在这里接入
#   cmake -DSONY_SDK_DIR=/path/to/CrSDK ..
set(SONY_SDK_DIR "" CACHE PATH "索尼 Camera Remote SDK 根目录（不提交进仓库）")
