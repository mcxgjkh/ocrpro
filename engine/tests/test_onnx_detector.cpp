#include "recognition/onnx_text_detector.hpp"

#include <cstdlib>
#include <iostream>

#include "image/image.hpp"
#include "test_framework.hpp"

using namespace ocrpro;
using namespace ocrpro::recognition;

OCRPRO_TEST(onnx_text_detector_finds_lines_when_available) {
  const char* det_model = std::getenv("OCRPRO_TEST_DET_MODEL");
  if (!det_model || !*det_model) {
    std::cout << "  SKIP: set OCRPRO_ONNXRUNTIME_LIB and OCRPRO_TEST_DET_MODEL to run\n";
    return;
  }
  OnnxDetectorConfig config;
  config.model_path = det_model;
  config.intra_op_threads = 1;
  std::string error;
  auto detector = OnnxTextDetector::create(config, &error);
  REQUIRE(detector != nullptr);
  CHECK_EQ(detector->id(), std::string("ppocrv4-onnx-det"));

  const image::Image page = image::load("testdata/original/english/en_notes_01.png");
  const auto regions = detector->detect(page, {});
  CHECK(regions.size() >= 2);
  for (const auto& r : regions) {
    CHECK(r.rect.w > 20 && r.rect.h > 8);
    CHECK(r.rect.x >= 0 && r.rect.y >= 0);
    CHECK(r.rect.right() <= page.width + 1 && r.rect.bottom() <= page.height + 1);
    CHECK(r.score >= 0.5 && r.score <= 1.0);
    CHECK_EQ(r.quad.size(), static_cast<size_t>(4));
  }
  std::cout << "  detected " << regions.size() << " regions on synthetic page\n";

  // Optional real page check.
  if (const char* real_path = std::getenv("OCRPRO_TEST_REAL_IMAGE")) {
    if (*real_path) {
      const image::Image real = image::load(real_path);
      const auto real_regions = detector->detect(real, {});
      CHECK(real_regions.size() >= 10);
      std::cout << "  detected " << real_regions.size() << " regions on real page\n";
    }
  }
}
