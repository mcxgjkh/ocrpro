#include "image/preprocess.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

#include "test_framework.hpp"
#include "test_paths.hpp"

using namespace ocrpro;
using namespace ocrpro::image;

namespace {

Image make_bimodal(int w, int h) {
  Image img(w, h, 1, 230);
  for (int y = 10; y < h - 10; ++y) {
    for (int x = 10; x < w - 10; ++x) {
      img.pixel(x, y)[0] = 30;
    }
  }
  return img;
}

Image make_text_like(int w, int h, int line_count, bool vertical = false) {
  Image img(w, h, 1, 255);
  const int margin = 20;
  for (int i = 0; i < line_count; ++i) {
    if (!vertical) {
      const int y = margin + i * (h - 2 * margin) / line_count;
      for (int yy = y; yy < y + 8 && yy < h; ++yy) {
        for (int x = margin; x < w - margin; ++x) {
          if ((x / 6) % 3 != 2) img.pixel(x, yy)[0] = 20;
        }
      }
    } else {
      const int x = margin + i * (w - 2 * margin) / line_count;
      for (int xx = x; xx < x + 8 && xx < w; ++xx) {
        for (int y = margin; y < h - margin; ++y) {
          if ((y / 6) % 3 != 2) img.pixel(xx, y)[0] = 20;
        }
      }
    }
  }
  return img;
}

}  // namespace

OCRPRO_TEST(image_from_raw_and_gray_conversion) {
  bool threw = false;
  try {
    from_raw(0, 5, 1, {});
  } catch (const std::invalid_argument&) {
    threw = true;
  }
  CHECK(threw);

  threw = false;
  try {
    from_raw(2, 2, 2, std::vector<uint8_t>(8, 0));
  } catch (const std::invalid_argument&) {
    threw = true;
  }
  CHECK(threw);

  Image rgb(2, 1, 3);
  rgb.pixel(0, 0)[0] = 255;  // red
  rgb.pixel(1, 0)[0] = 0;
  rgb.pixel(1, 0)[1] = 255;  // green
  const Image gray = to_gray(rgb);
  CHECK_EQ(gray.channels, 1);
  CHECK(gray.pixel(0, 0)[0] >= 75 && gray.pixel(0, 0)[0] <= 77);   // ~0.299*255
  CHECK(gray.pixel(1, 0)[0] >= 149 && gray.pixel(1, 0)[0] <= 151); // ~0.587*255
}

OCRPRO_TEST(image_png_roundtrip) {
  Image img(7, 5, 3);
  for (size_t i = 0; i < img.data.size(); ++i) img.data[i] = static_cast<uint8_t>(i * 5);
  const std::vector<uint8_t> png = encode_png(img);
  CHECK(png.size() > 20);

  const std::string path = ::ocrpro::test::temp_path("ocrpro_test_roundtrip.png");
  save_png(path, img);
  const Image loaded = load(path);
  CHECK_EQ(loaded.width, 7);
  CHECK_EQ(loaded.height, 5);
  CHECK_EQ(loaded.channels, 3);
  CHECK(loaded.data == img.data);
  std::remove(path.c_str());

  bool threw = false;
  try {
    load(::ocrpro::test::temp_path("does_not_exist_ocrpro.png"));
  } catch (const std::runtime_error&) {
    threw = true;
  }
  CHECK(threw);
}

OCRPRO_TEST(image_resize_preserves_average) {
  Image img = make_bimodal(40, 40);
  const Image small = resize(img, 20, 20);
  CHECK_EQ(small.width, 20);
  CHECK_EQ(small.height, 20);
  // Center remains dark, corner remains light.
  CHECK(small.pixel(10, 10)[0] < 60);
  CHECK(small.pixel(1, 1)[0] > 200);
}

OCRPRO_TEST(image_rotate_90_swaps_dimensions) {
  Image img(2, 1, 1);
  img.pixel(0, 0)[0] = 10;
  img.pixel(1, 0)[0] = 200;
  const Image rotated = rotate(img, 90.0);
  CHECK_EQ(rotated.width, 1);
  CHECK_EQ(rotated.height, 2);
  // Clockwise rotation: original left pixel ends up at the top.
  CHECK(rotated.pixel(0, 0)[0] <= 12);
  CHECK(rotated.pixel(0, 1)[0] >= 198);
}

OCRPRO_TEST(image_crop_bounds) {
  Image img = make_bimodal(50, 50);
  const Image c = crop(img, 5, 5, 20, 30);
  CHECK_EQ(c.width, 20);
  CHECK_EQ(c.height, 30);
  CHECK(crop(img, 60, 60, 5, 5).empty());
}

OCRPRO_TEST(image_otsu_and_threshold) {
  Image img = make_bimodal(100, 100);
  const int t = otsu_threshold(img);
  CHECK(t >= 30 && t < 230);
  const Image bin = threshold(img, t);
  CHECK_EQ(bin.pixel(0, 0)[0], 255);
  CHECK_EQ(bin.pixel(50, 50)[0], 0);
}

OCRPRO_TEST(image_adaptive_threshold_handles_gradient) {
  Image img(80, 60, 1);
  for (int y = 0; y < 60; ++y) {
    for (int x = 0; x < 80; ++x) {
      const uint8_t bg = static_cast<uint8_t>(120 + x * 100 / 80);  // 120..220 gradient
      img.pixel(x, y)[0] = bg;
    }
  }
  // Dark strokes in the middle.
  for (int y = 25; y < 35; ++y) {
    for (int x = 20; x < 60; ++x) img.pixel(x, y)[0] = 20;
  }
  const Image bin = adaptive_threshold(img, 15, 10.0);
  CHECK_EQ(bin.pixel(5, 5)[0], 255);    // background stays white
  CHECK_EQ(bin.pixel(40, 30)[0], 0);    // stroke becomes black
  CHECK_EQ(bin.pixel(75, 55)[0], 255);  // dark end of gradient still white
}

OCRPRO_TEST(image_remove_shadows_flattens_background) {
  Image img(120, 120, 1);
  for (int y = 0; y < 120; ++y) {
    for (int x = 0; x < 120; ++x) {
      const double bg = 140.0 + (x + y) * 0.6;  // 140..284 clamp 255
      img.pixel(x, y)[0] = static_cast<uint8_t>(std::min(255.0, bg));
    }
  }
  for (int y = 55; y < 65; ++y) {
    for (int x = 55; x < 65; ++x) img.pixel(x, y)[0] = 30;
  }
  const Image fixed = remove_shadows(img, 31);
  // Background becomes nearly uniform white-ish.
  const int p1 = fixed.pixel(10, 10)[0];
  const int p2 = fixed.pixel(110, 110)[0];
  CHECK(std::abs(p1 - p2) < 30);
  CHECK(p1 > 200);
  CHECK(fixed.pixel(60, 60)[0] < 150);  // ink stays dark relative to background
  // Source untouched.
  CHECK_EQ(img.pixel(10, 10)[0], static_cast<uint8_t>(std::min(255.0, 140.0 + 20 * 0.6)));
}

OCRPRO_TEST(image_median_and_unsharp) {
  Image img(30, 30, 1, 200);
  img.pixel(15, 15)[0] = 0;  // salt
  const Image denoised = median_denoise(img);
  CHECK_EQ(denoised.pixel(15, 15)[0], 200);

  Image blurred_edge(20, 20, 1, 128);
  for (int y = 0; y < 20; ++y) {
    for (int x = 10; x < 20; ++x) blurred_edge.pixel(x, y)[0] = 180;
  }
  const Image sharp = unsharp_mask(blurred_edge, 1.5);
  CHECK(sharp.pixel(9, 10)[0] < sharp.pixel(10, 10)[0]);
}

OCRPRO_TEST(image_skew_estimation_and_deskew) {
  Image img = make_text_like(400, 300, 8);
  const Image tilted = rotate(img, 4.0);
  const double angle = estimate_skew_angle(tilted, 8.0, 0.5);
  CHECK_NEAR(angle, 4.0, 1.1);

  PreprocessOptions opt;
  opt.auto_deskew = true;
  const PreprocessResult res = preprocess(tilted, opt);
  CHECK_NEAR(res.deskew_angle, 4.0, 1.1);
  // After deskew the projection profile is sharply horizontal again.
  const double residual = estimate_skew_angle(res.image, 8.0, 0.5);
  CHECK(std::abs(residual) <= 1.0);

  // Blank image should not invent an angle.
  const Image blank(100, 100, 1, 255);
  CHECK_NEAR(estimate_skew_angle(blank), 0.0, 1e-9);
}

OCRPRO_TEST(image_content_bounds_and_orientation) {
  Image img(200, 150, 1, 255);
  for (int y = 30; y < 110; ++y) {
    for (int x = 20; x < 180; ++x) img.pixel(x, y)[0] = 10;
  }
  const Rect bounds = detect_content_bounds(img, 0);
  CHECK(bounds.x <= 21 && bounds.x >= 19);
  CHECK(bounds.y <= 31 && bounds.y >= 29);
  CHECK(bounds.w >= 158 && bounds.w <= 162);
  CHECK(bounds.h >= 78 && bounds.h <= 82);

  const Image horizontal = make_text_like(300, 400, 8, false);
  CHECK_EQ(detect_orientation(horizontal), 0);
  const Image vertical = make_text_like(400, 300, 8, true);
  CHECK_EQ(detect_orientation(vertical), 90);
}

OCRPRO_TEST(image_perspective_warp_identity_and_quad) {
  Image img(40, 30, 1);
  for (int y = 0; y < 30; ++y) {
    for (int x = 0; x < 40; ++x) img.pixel(x, y)[0] = static_cast<uint8_t>((x * 3 + y * 2) % 255);
  }
  const std::vector<Point> full = {{0, 0}, {40, 0}, {40, 30}, {0, 30}};
  const Image same = perspective_warp(img, full, 40, 30);
  CHECK_EQ(same.width, 40);
  CHECK_EQ(same.height, 30);
  CHECK(std::abs(same.pixel(20, 15)[0] - img.pixel(20, 15)[0]) <= 2);

  // Warping a known central quad crops around it.
  const std::vector<Point> inner = {{10, 5}, {30, 5}, {30, 25}, {10, 25}};
  const Image w = perspective_warp(img, inner, 20, 20);
  CHECK_EQ(w.width, 20);
  CHECK_EQ(w.height, 20);
  CHECK(std::abs(w.pixel(10, 10)[0] - img.pixel(20, 15)[0]) <= 3);

  bool threw = false;
  try {
    perspective_warp(img, {{0, 0}, {1, 0}, {1, 1}}, 10, 10);
  } catch (const std::invalid_argument&) {
    threw = true;
  }
  CHECK(threw);
}

OCRPRO_TEST(image_plan_tiles_covers_page) {
  const auto single = plan_tiles(800, 600, 1280, 64);
  CHECK_EQ(single.size(), static_cast<size_t>(1));
  CHECK_EQ(single[0].rect.w, 800.0);

  const int W = 3000;
  const int H = 2000;
  const auto tiles = plan_tiles(W, H, 1280, 64);
  CHECK(tiles.size() > 1);
  // Every tile stays within bounds and respects max_side.
  for (const auto& t : tiles) {
    CHECK(t.rect.w <= 1280.0);
    CHECK(t.rect.h <= 1280.0);
    CHECK(t.rect.x >= 0 && t.rect.y >= 0);
    CHECK(t.rect.right() <= W && t.rect.bottom() <= H);
  }
  // Check full coverage on a coarse grid.
  for (int y = 0; y < H; y += 100) {
    for (int x = 0; x < W; x += 100) {
      bool covered = false;
      for (const auto& t : tiles) {
        if (t.rect.contains(x + 0.5, y + 0.5)) {
          covered = true;
          break;
        }
      }
      CHECK(covered);
      if (!covered) return;
    }
  }
}

OCRPRO_TEST(image_merge_tile_boxes_deduplicates) {
  const auto tiles = plan_tiles(2000, 600, 1280, 64);
  REQUIRE(tiles.size() >= 2);
  std::vector<std::vector<ScoredBox>> boxes(tiles.size());
  // Same full-page box detected in the overlap of both tiles.
  const double second_tile_x = 1280 - 64;
  boxes[0].push_back({{1220, 500, 100, 40}, 0.9});
  boxes[0].push_back({{300, 100, 80, 30}, 0.8});
  boxes[1].push_back({{1220 - second_tile_x, 500, 100, 40}, 0.7});
  boxes[1].push_back({{10, 200, 60, 25}, 0.6});
  const auto merged = merge_tile_boxes(tiles, boxes, 0.5);
  CHECK_EQ(merged.size(), static_cast<size_t>(3));
  CHECK_NEAR(merged[0].y, 100.0, 15.0);  // sorted top-to-bottom
}

OCRPRO_TEST(preprocess_pipeline_never_mutates_source) {
  Image src = make_bimodal(60, 40);
  const Image copy = src.clone();
  PreprocessOptions opt;
  opt.grayscale = true;
  opt.binarize = true;
  opt.rotate_degrees = 0.0;
  opt.contrast = 1.4;
  const PreprocessResult res = preprocess(src, opt);
  CHECK(src.data == copy.data);
  CHECK(!res.image.empty());
  CHECK_EQ(res.image.channels, 1);
  CHECK_EQ(res.image.width, 60);
  CHECK_EQ(res.image.pixel(30, 20)[0], 0);
  CHECK_EQ(res.image.pixel(2, 2)[0], 255);
}

OCRPRO_TEST(image_merge_tile_boxes_stitches_line_across_seams) {
  const auto tiles = plan_tiles(3000, 600, 1280, 64);
  REQUIRE(tiles.size() == 3);
  std::vector<std::vector<ScoredBox>> boxes(tiles.size());
  // A single text line from x=200..2900 cut by both vertical tile seams.
  for (size_t i = 0; i < tiles.size(); ++i) {
    const double tx = tiles[i].rect.x;
    const double x0 = std::max(200.0, tx);
    const double x1 = std::min(2900.0, tx + tiles[i].rect.w);
    boxes[i].push_back({{x0 - tx, 100.0, x1 - x0, 40.0}, 0.9});
    // A second aligned line below must stay a separate region.
    boxes[i].push_back({{x0 - tx, 200.0, x1 - x0, 40.0}, 0.9});
  }
  const auto merged = merge_tile_boxes(tiles, boxes, 0.5);
  REQUIRE(merged.size() == 2);
  CHECK(std::abs(merged[0].x - 200.0) < 1e-6);
  CHECK(std::abs(merged[0].w - 2700.0) < 1e-6);
  CHECK(std::abs(merged[0].y - 100.0) < 1e-6);
  CHECK(std::abs(merged[1].y - 200.0) < 1e-6);
  CHECK(std::abs(merged[1].w - 2700.0) < 1e-6);
}

OCRPRO_TEST(image_merge_tile_boxes_keeps_same_tile_words_separate) {
  const auto tiles = plan_tiles(3000, 600, 1280, 64);
  REQUIRE(tiles.size() == 3);
  std::vector<std::vector<ScoredBox>> boxes(tiles.size());
  // Two words inside one tile (gap 80px) must not be merged.
  boxes[0].push_back({{100.0, 100.0, 200.0, 40.0}, 0.9});
  boxes[0].push_back({{380.0, 100.0, 200.0, 40.0}, 0.9});
  // Same column band across a seam but different rows must not be merged either.
  boxes[0].push_back({{1000.0, 300.0, 280.0, 40.0}, 0.9});
  boxes[1].push_back({{100.0, 420.0, 400.0, 40.0}, 0.9});
  const auto merged = merge_tile_boxes(tiles, boxes, 0.5);
  CHECK_EQ(merged.size(), static_cast<size_t>(4));
}

OCRPRO_TEST(image_merge_tile_boxes_merges_vertical_seam_fragments) {
  const auto tiles = plan_tiles(600, 3000, 1280, 64);
  REQUIRE(tiles.size() == 3);
  std::vector<std::vector<ScoredBox>> boxes(tiles.size());
  for (size_t i = 0; i < tiles.size(); ++i) {
    const double ty = tiles[i].rect.y;
    const double y0 = std::max(150.0, ty);
    const double y1 = std::min(2850.0, ty + tiles[i].rect.h);
    boxes[i].push_back({{80.0, y0 - ty, 300.0, y1 - y0}, 0.8});
  }
  const auto merged = merge_tile_boxes(tiles, boxes, 0.5);
  REQUIRE(merged.size() == 1);
  CHECK(std::abs(merged[0].y - 150.0) < 1e-6);
  CHECK(std::abs(merged[0].h - 2700.0) < 1e-6);
}
