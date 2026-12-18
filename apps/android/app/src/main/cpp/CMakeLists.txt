cmake_minimum_required(VERSION 3.22)
project(ocrpro_jni CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Repository root: cpp -> main -> src -> app -> android -> apps -> OCRPro
set(OCRPRO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../../../../..")
set(OCRPRO_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(OCRPRO_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(OCRPRO_BUILD_BENCH OFF CACHE BOOL "" FORCE)
set(OCRPRO_BUILD_CLI OFF CACHE BOOL "" FORCE)
add_subdirectory("${OCRPRO_ROOT}" ocrpro_build EXCLUDE_FROM_ALL)

add_library(ocrpro_jni SHARED
  ocrpro_jni.cpp
  ${OCRPRO_ROOT}/engine/capi/ocrpro_c_api.cpp
)
target_link_libraries(ocrpro_jni PRIVATE ocrpro_core)
