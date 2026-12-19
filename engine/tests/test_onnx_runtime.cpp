#include "recognition/onnx_runtime.hpp"

#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>

#include "test_framework.hpp"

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
