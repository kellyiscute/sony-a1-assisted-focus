cmake_minimum_required(VERSION 3.18)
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
add_executable(test_models tests/test_models.cpp)
target_link_libraries(test_models af_detector)

# 逻辑测试（不需要相机和模型）
add_executable(af_assist_stub src/af_assist.cpp)
target_compile_definitions(af_assist_stub PRIVATE STUB)
target_include_directories(af_assist_stub PRIVATE src)
add_executable(test_tracker tests/test_tracker.cpp)
target_include_directories(test_tracker PRIVATE src)
add_executable(test_mobile tests/test_mobile.cpp src/mobile_session.cpp)
target_include_directories(test_mobile PRIVATE src)
target_link_libraries(test_mobile PRIVATE pthread)

# 主程序（SonyCamera 写好之前只能编译，运行会提示未实现）
add_executable(af_assist src/af_assist.cpp)
target_link_libraries(af_assist af_detector)

# 索尼 Camera Remote SDK（不提交进仓库）
#   cmake -DSONY_SDK_DIR=/root/sdk ..
set(SONY_SDK_DIR "" CACHE PATH "索尼 Camera Remote SDK 根目录")
if(SONY_SDK_DIR)
  if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$")
    set(cr_platform linux_arm_v8)
  elseif(CMAKE_SYSTEM_PROCESSOR STREQUAL "x86_64")
    set(cr_platform linux_x86_64)
  else()
    message(FATAL_ERROR "Unsupported SDK architecture: ${CMAKE_SYSTEM_PROCESSOR}")
  endif()
  find_path(CRSDK_INCLUDE CameraRemote_SDK.h PATHS "${SONY_SDK_DIR}/headers" "${SONY_SDK_DIR}/app/CRSDK" "${SONY_SDK_DIR}/CRSDK" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
  find_library(CRSDK_CORE Cr_Core PATHS "${SONY_SDK_DIR}/${cr_platform}" "${SONY_SDK_DIR}/external/crsdk" "${SONY_SDK_DIR}" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
  get_filename_component(CRSDK_LIBDIR "${CRSDK_CORE}" DIRECTORY)

  add_library(sony_camera STATIC src/sony_camera.cpp)
  target_compile_options(sony_camera PRIVATE -fsigned-char)
  target_include_directories(sony_camera PUBLIC src "${CRSDK_INCLUDE}")
  target_link_libraries(sony_camera PUBLIC "${CRSDK_CORE}" pthread dl)

  target_compile_definitions(af_assist PRIVATE HAVE_SONY_CAMERA)
  target_sources(af_assist PRIVATE src/mobile_session.cpp)
  target_link_libraries(af_assist sony_camera)

  add_executable(lv_dump tools/lv_dump.cpp)
  target_link_libraries(lv_dump sony_camera PkgConfig::TURBOJPEG)
  add_executable(af_poke tools/af_poke.cpp)
  target_link_libraries(af_poke sony_camera)

  if(NOT CMAKE_CROSSCOMPILING AND NOT EXISTS "${CMAKE_BINARY_DIR}/CrAdapter")
    file(CREATE_LINK "${CRSDK_LIBDIR}/CrAdapter" "${CMAKE_BINARY_DIR}/CrAdapter" SYMBOLIC)
  endif()
endif()
