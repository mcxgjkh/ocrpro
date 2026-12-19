#include "recognition/onnx_runtime.hpp"

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <string>

#include "test_framework.hpp"
#include "test_paths.hpp"

using namespace ocrpro::recognition;

OCRPRO_TEST(onnx_runtime_loads_real_ppocr_rec_model_when_available) {
  const char* lib_path = std::getenv("OCRPRO_ONNXRUNTIME_LIB");
  const char* model_path = std::getenv("OCRPRO_TEST_REC_MODEL");
  if (!lib_path || !*lib_path || !model_path || !*model_path) {
    std::cout << "  SKIP: set OCRPRO_ONNXRUNTIME_LIB and OCRPRO_TEST_REC_MODEL to run\n";
    return;
  }
  auto& runtime = OnnxRuntimeLibrary::shared();
  CHECK_MSG(runtime.ensure_loaded(lib_path), runtime.error());
  REQUIRE(runtime.loaded());
  CHECK(!runtime.version_string().empty());

  std::string error;
  auto session = OnnxSession::create(model_path, 1, &error);
  REQUIRE(session != nullptr);
  CHECK_MSG(!error.empty() || session != nullptr, error);

  const auto inputs = session->inputs();
  REQUIRE(inputs.size() == 1);
  CHECK_EQ(inputs[0].name, std::string("x"));
  CHECK_EQ(inputs[0].shape.size(), static_cast<size_t>(4));

  const auto outputs = session->outputs();
  REQUIRE(outputs.size() == 1);
  CHECK_EQ(outputs[0].shape.size(), static_cast<size_t>(3));
  CHECK_EQ(outputs[0].shape[2], static_cast<int64_t>(6625));  // PP-OCRv4 charset

  const std::string characters = session->metadata("character");
  CHECK(characters.size() > 10000);
  std::istringstream lines(characters);
  int line_count = 0;
  std::string line;
  while (std::getline(lines, line)) ++line_count;
  CHECK_EQ(line_count, 6623);  // 6625 classes - blank + space handled by decoder

  // Invalid input shape must fail cleanly (no crash, error reported).
  OnnxTensor bad;
  bad.shape = {1, 3, 48, 320};
  bad.data.assign(3 * 48 * 320, 0.0f);
  OnnxTensor out;
  std::string run_error;
  const bool ok = session->run("wrong_input_name", bad, outputs[0].name, &out, &run_error);
  CHECK(!ok);
  CHECK(!run_error.empty());
}

OCRPRO_TEST(onnx_runtime_run_typed_int64_bool_inputs_with_formula_models_when_available) {
  const char* lib_path = std::getenv("OCRPRO_ONNXRUNTIME_LIB");
  const char* dir = std::getenv("OCRPRO_TEST_FORMULA_DIR");
  if (!lib_path || !*lib_path || !dir || !*dir) {
    std::cout << "  SKIP: set OCRPRO_ONNXRUNTIME_LIB and OCRPRO_TEST_FORMULA_DIR to run\n";
    return;
  }
  auto& runtime = OnnxRuntimeLibrary::shared();
  CHECK_MSG(runtime.ensure_loaded(lib_path), runtime.error());
  const std::string base(dir);
  std::string error;
  auto encoder = OnnxSession::create(base + "/encoder.onnx", 1, &error);
  REQUIRE(encoder != nullptr);
  auto decoder = OnnxSession::create(base + "/decoder.onnx", 1, &error);
  REQUIRE(decoder != nullptr);

  // Deterministic small input through the encoder, then one decoder step whose
  // token ids are int64 and attention mask is bool (float-only run() cannot do this).
  std::vector<float> image(1 * 1 * 32 * 32, 0.0f);
  OnnxTensor context;
  REQUIRE(encoder->run_typed({make_float_input("input", {1, 1, 32, 32}, image)}, "output", &context, &error));
  REQUIRE(context.shape.size() == 3);
  CHECK_EQ(context.shape[0], static_cast<int64_t>(1));
  CHECK(!context.data.empty());

  std::vector<int64_t> ids{1};
  std::vector<uint8_t> mask{1};
  OnnxTensor logits;
  const std::vector<std::string> in_names = decoder->multi_input_names();
  REQUIRE(in_names.size() == 3);
  const bool ok = decoder->run_typed(
      {make_int64_input(in_names[0], {1, 1}, ids), make_bool_input(in_names[1], {1, 1}, mask),
       make_float_input(in_names[2], context.shape, context.data)},
      "output", &logits, &error);
  REQUIRE(ok);
  REQUIRE(logits.shape.size() == 3);
  CHECK_EQ(logits.shape[0], static_cast<int64_t>(1));
  CHECK_EQ(logits.shape[1], static_cast<int64_t>(1));
  CHECK_EQ(logits.shape[2], static_cast<int64_t>(8000));

  // Size mismatch is rejected before calling into the runtime.
  OnnxTensor ignored;
  std::string mismatch;
  CHECK(!decoder->run_typed({make_int64_input(in_names[0], {1, 2}, ids)}, "output", &ignored, &mismatch));
  CHECK(mismatch.find("size mismatch") != std::string::npos);
}

OCRPRO_TEST(onnx_session_writes_profile_file_when_requested) {
  const char* lib_path = std::getenv("OCRPRO_ONNXRUNTIME_LIB");
  const char* model_path = std::getenv("OCRPRO_TEST_REC_MODEL");
  if (!lib_path || !*lib_path || !model_path || !*model_path) {
    std::cout << "  SKIP: set OCRPRO_ONNXRUNTIME_LIB and OCRPRO_TEST_REC_MODEL to run\n";
    return;
  }
  auto& runtime = OnnxRuntimeLibrary::shared();
  CHECK_MSG(runtime.ensure_loaded(lib_path), runtime.error());
  const std::string dir = ocrpro::test::temp_path("ocrpro_ort_prof_test");
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  {
    OnnxSessionConfig config;
    config.threads = 1;
    config.warmup = false;
    config.log_severity_level = 3;
    config.profile_prefix = dir + "/prof";
    std::string error;
    auto session = OnnxSession::create(model_path, config, &error);
    REQUIRE(session != nullptr);
  }
  bool found = false;
  for (const auto& entry : std::filesystem::directory_iterator(dir)) {
    const std::string name = entry.path().filename().string();
    if (name.rfind("prof", 0) == 0) found = true;
  }
  CHECK(found);
  std::filesystem::remove_all(dir);
}
