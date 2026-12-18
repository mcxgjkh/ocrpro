#include "detection/detector.hpp"

#include "test_framework.hpp"

using namespace ocrpro;
using namespace ocrpro::image;
using namespace ocrpro::detection;

namespace {

Image make_note_lines(int w, int h, int lines) {
  Image img(w, h, 1, 235);
  const int margin = 20;
  const int spacing = (h - 2 * margin) / lines;
  for (int i = 0; i < lines; ++i) {
    const int y = margin + i * spacing + spacing / 4;
    for (int dy = 0; dy < 10; ++dy) {
      for (int x = margin; x < w - margin; ++x) {
        // Glyph-like blobs with 4px gaps every 14px.
        if ((x % 14) < 10) img.pixel(x, y + dy)[0] = 25;
      }
    }
  }
  return img;
}

}  // namespace

OCRPRO_TEST(detector_finds_handwritten_style_lines) {
  const Image img = make_note_lines(420, 260, 4);
  ClassicalTextDetector detector;
  const auto regions = detector.detect(img, {});
  CHECK_EQ(regions.size(), static_cast<size_t>(4));
  for (const auto& r : regions) {
    CHECK(r.rect.w > 300);
    CHECK(r.rect.h >= 8);
    CHECK(r.score > 0.3 && r.score <= 1.0);
    CHECK_EQ(r.quad.size(), static_cast<size_t>(4));
  }
  // Regions are ordered top to bottom.
  for (size_t i = 1; i < regions.size(); ++i) {
    CHECK(regions[i].rect.y > regions[i - 1].rect.y);
  }
}

OCRPRO_TEST(detector_handles_blank_and_noise) {
  ClassicalTextDetector detector;
  const Image blank(200, 200, 1, 255);
  CHECK(detector.detect(blank, {}).empty());

  Image speck(100, 100, 1, 255);
  speck.pixel(50, 50)[0] = 0;
  speck.pixel(51, 50)[0] = 0;
  CHECK(detector.detect(speck, {}).empty());
}

OCRPRO_TEST(detector_does_not_merge_far_columns) {
  Image img(400, 120, 1, 255);
  // Left block
  for (int y = 40; y < 56; ++y)
    for (int x = 20; x < 120; ++x) img.pixel(x, y)[0] = 20;
  // Right block far away
  for (int y = 40; y < 56; ++y)
    for (int x = 280; x < 380; ++x) img.pixel(x, y)[0] = 20;
  ClassicalTextDetector detector;
  const auto regions = detector.detect(img, {});
  CHECK_EQ(regions.size(), static_cast<size_t>(2));
  CHECK(regions[0].rect.x < 30);
  CHECK(regions[1].rect.x > 270);
}

OCRPRO_TEST(detector_ignores_page_rules_and_vertical_borders) {
  Image img(400, 220, 1, 250);
  // Text line
  for (int y = 60; y < 76; ++y)
    for (int x = 40; x < 300; ++x)
      if ((x % 12) < 8) img.pixel(x, y)[0] = 20;
  // Long horizontal ruled line and tall vertical border (must not become regions).
  for (int x = 10; x < 390; ++x) img.pixel(x, 120)[0] = 40;
  for (int y = 5; y < 215; ++y) img.pixel(390, y)[0] = 30;
  for (int y = 5; y < 215; ++y) img.pixel(391, y)[0] = 30;
  ClassicalTextDetector detector;
  const auto regions = detector.detect(img, {});
  CHECK_EQ(regions.size(), static_cast<size_t>(1));
  if (!regions.empty()) {
    CHECK(regions[0].rect.h < 40);
    CHECK(regions[0].rect.w < 350);
  }
}
