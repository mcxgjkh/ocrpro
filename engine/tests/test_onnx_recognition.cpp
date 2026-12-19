#include "recognition/onnx_recognition_engine.hpp"

#include <cstdlib>
#include <iostream>
#include <vector>

#include "image/image.hpp"
#include "image/preprocess.hpp"
#include "detection/detector.hpp"
#include "test_framework.hpp"

using namespace ocrpro;
using namespace ocrpro::recognition;

OCRPRO_TEST(ctc_greedy_decode_collapses_repeats_and_skips_blank) {
  const std::vector<std::string> alphabet = {"blank", "a", "b", " "};
  // Each timestep row sums arbitrarily; argmax sequence: b, b, blank, a, space, blank.
  const int64_t T = 6;
  const int64_t C = 4;
  std::vector<float> logits(T * C, -5.0f);
  const int seq[T] = {2, 2, 0, 1, 3, 0};
  for (int64_t t = 0; t < T; ++t) logits[t * C + seq[t]] = 5.0f;
  const auto result = decode_ctc_greedy(logits.data(), T, C, alphabet);
  CHECK_EQ(result.text, std::string("ba "));
  CHECK(result.confidence > 0.9);
  CHECK(result.confidence <= 1.0);
}

OCRPRO_TEST(ctc_greedy_decode_empty_or_mismatched) {
  const std::vector<std::string> alphabet = {"blank", "a"};
  std::vector<float> one = {5.0f, -5.0f};
  const auto r = decode_ctc_greedy(one.data(), 1, 2, alphabet);
  CHECK(r.text.empty());
  CHECK_NEAR(r.confidence, 0.0, 1e-9);
  CHECK(decode_ctc_greedy(nullptr, 2, 2, alphabet).text.empty());
}

OCRPRO_TEST(onnx_recognition_engine_reads_printed_and_real_crops_when_available) {
  const char* model_path = std::getenv("OCRPRO_TEST_REC_MODEL");
  if (!model_path || !*model_path) {
    std::cout << "  SKIP: set OCRPRO_TEST_REC_MODEL (and optionally OCRPRO_ONNXRUNTIME_LIB)\n";
    return;
  }
  OnnxRecognitionConfig config;
  config.model_path = model_path;
  config.intra_op_threads = 1;
  std::string error;
  auto engine = OnnxRecognitionEngine::create(config, &error);
  REQUIRE(engine != nullptr);
  CHECK(engine->available());
  // Backend string carries the real execution provider, e.g. "onnxruntime:cpu".
  CHECK(engine->backend().rfind("onnxruntime", 0) == 0);

  // Printed English line from the synthetic baseline (local repo testdata exists).
  const image::Image page = image::load("testdata/original/english/en_notes_01.png");
  RecognitionRequest request;
  request.crop = image::crop(page, 55, 165, 680, 70);
  request.bbox = {55, 165, 680, 70};
  const auto response = engine->recognize(request);
  CHECK_MSG(response.ok(), response.error);
  if (response.ok()) {
    const auto* best = response.best();
    CHECK(best->text.size() >= 8);
    CHECK(best->confidence > 0.3);
    std::cout << "  printed crop -> [" << best->text << "] conf=" << best->confidence << "\n";
  }

  // Optional real handwriting crop when the caller points at a local sample page.
  if (const char* real_path = std::getenv("OCRPRO_TEST_REAL_IMAGE")) {
    if (*real_path) {
      const image::Image real = image::load(real_path);
      image::PreprocessOptions pre_opts;
      const auto pre = image::preprocess(real, pre_opts);
      detection::ClassicalTextDetector detector;
      const auto regions = detector.detect(pre.image, {});
      int tested = 0;
      for (const auto& region : regions) {
        if (region.rect.w < 150 || region.rect.h < 12 || tested >= 2) continue;
        const int x = static_cast<int>(region.rect.x);
        const int y = static_cast<int>(region.rect.y);
        const int w = static_cast<int>(region.rect.w);
        const int h = static_cast<int>(region.rect.h);
        RecognitionRequest rr;
        rr.crop = image::crop(pre.image, x, y, w, h);
        rr.bbox = region.rect;
        const auto real_resp = engine->recognize(rr);
        CHECK_MSG(real_resp.ok(), real_resp.error);
        if (real_resp.ok()) {
          // Classical detection boxes on real scans are approximate; recognition output
          // quality depends on detection. Log only here (quality tracked in OCR_EVALUATION).
          std::cout << "  real crop -> [" << real_resp.best()->text << "] conf="
                    << real_resp.best()->confidence << "\n";
        }
        ++tested;
      }
      CHECK(tested >= 1);
    }
  }
}
