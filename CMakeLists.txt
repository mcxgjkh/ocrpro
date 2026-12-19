cmake_minimum_required(VERSION 3.20)
project(ocrpro_engine VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(OCRPRO_BUILD_TESTS "Build the engine unit tests" ON)
option(OCRPRO_BUILD_SHARED "Build the shared C ABI library (libocrpro)" ON)
option(OCRPRO_BUILD_BENCH "Build the ocrpro_bench benchmark tool" ON)
option(OCRPRO_BUILD_CLI "Build the ocrpro_cli tool" ON)
option(OCRPRO_ENABLE_SANITIZERS "Enable address/undefined sanitizers for tests" OFF)

if(MSVC)
  add_compile_options(/W4 /utf-8)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

find_package(ZLIB REQUIRED)

# ---------------------------------------------------------------------------
# Core engine (static library, pure C++20, no platform UI dependencies)
# ---------------------------------------------------------------------------
add_library(ocrpro_core STATIC
  engine/core/types.cpp
  engine/document/odm.cpp
  engine/confidence/calibration.cpp
  engine/image/image.cpp
  engine/image/stb_impl.cpp
  engine/image/preprocess.cpp
  engine/detection/detector.cpp
  engine/layout/layout_analyzer.cpp
  engine/layout/onnx_layout_detector.cpp
  engine/layout/neural_layout.cpp
  engine/pipeline/pipeline.cpp
  engine/language/language_router.cpp
  engine/pdf_text/pdf_text_extractor.cpp
  exporter/zip_writer.cpp
  exporter/docx/docx_exporter.cpp
  exporter/formula/latex_omml.cpp
  exporter/pdf/pdf_exporter.cpp
  exporter/pdf/ttf_font.cpp
  engine/core/sha256.cpp
  engine/interfaces/recognition.cpp
  engine/recognition/replay_backend.cpp
  engine/recognition/onnx_runtime.cpp
  engine/recognition/gpu_backend.cpp
  engine/recognition/onnx_recognition_engine.cpp
  engine/recognition/onnx_text_detector.cpp
  engine/formula/formula_recognizer.cpp
  ml/model_manager/model_registry.cpp
  ml/model_manager/model_store.cpp
  ml/runtime/runtime_probe.cpp
)

target_include_directories(ocrpro_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/engine
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/onnxruntime
  ${CMAKE_CURRENT_SOURCE_DIR}/ml
  ${CMAKE_CURRENT_SOURCE_DIR}/exporter
  ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(ocrpro_core PUBLIC ZLIB::ZLIB ${CMAKE_DL_LIBS})
if(WIN32)
  target_link_libraries(ocrpro_core PUBLIC version)
endif()

target_compile_features(ocrpro_core PUBLIC cxx_std_20)

if(OCRPRO_ENABLE_SANITIZERS AND NOT MSVC)
  target_compile_options(ocrpro_core PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(ocrpro_core PUBLIC -fsanitize=address,undefined)
endif()

# ---------------------------------------------------------------------------
# Shared C ABI library consumed by Android (JNI) and Windows (P/Invoke)
# ---------------------------------------------------------------------------
if(OCRPRO_BUILD_SHARED)
  add_library(ocrpro SHARED
    engine/capi/ocrpro_c_api.cpp
  )
  target_include_directories(ocrpro PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/engine
  )
  target_link_libraries(ocrpro PRIVATE ocrpro_core)
  target_compile_definitions(ocrpro PRIVATE OCRPRO_BUILDING_DLL)
  set_target_properties(ocrpro PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
endif()

# ---------------------------------------------------------------------------
# Benchmark tool
# ---------------------------------------------------------------------------
if(OCRPRO_BUILD_BENCH)
  add_executable(ocrpro_bench benchmarks/ocrpro_bench.cpp)
  target_link_libraries(ocrpro_bench PRIVATE ocrpro_core)
endif()

if(OCRPRO_BUILD_CLI)
  add_executable(ocrpro_cli apps/cli/ocrpro_cli.cpp)
  target_link_libraries(ocrpro_cli PRIVATE ocrpro_core)
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if(OCRPRO_BUILD_TESTS)
  enable_testing()
  add_executable(ocrpro_core_tests
    engine/tests/test_main.cpp
    engine/tests/test_odm.cpp
    engine/tests/test_confidence.cpp
    engine/tests/test_image.cpp
    engine/tests/test_detector.cpp
    engine/tests/test_layout.cpp
    engine/tests/test_pipeline.cpp
    engine/tests/test_export_docx.cpp
    engine/tests/test_export_pdf.cpp
    engine/tests/test_capi.cpp
    engine/tests/test_onnx_runtime.cpp
    engine/tests/test_onnx_recognition.cpp
    engine/tests/test_onnx_detector.cpp
    engine/tests/test_formula.cpp
    engine/tests/test_ml.cpp
  )
  target_link_libraries(ocrpro_core_tests PRIVATE ocrpro_core)
  if(OCRPRO_BUILD_SHARED)
    target_link_libraries(ocrpro_core_tests PRIVATE ocrpro)
  endif()
  target_include_directories(ocrpro_core_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/engine/tests)
  file(TO_CMAKE_PATH "${CMAKE_CURRENT_SOURCE_DIR}" OCRPRO_REPO_ROOT_FWD)
  target_compile_definitions(ocrpro_core_tests PRIVATE OCRPRO_REPO_ROOT="${OCRPRO_REPO_ROOT_FWD}")
  target_compile_definitions(ocrpro_core_tests PRIVATE
    OCRPRO_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
  add_test(NAME ocrpro_core_tests COMMAND ocrpro_core_tests)
endif()
