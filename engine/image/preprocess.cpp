#include "image/preprocess.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace ocrpro::image {

namespace {

uint8_t clamp_byte(double v) {
  if (v <= 0.0) return 0;
  if (v >= 255.0) return 255;
  return static_cast<uint8_t>(std::lround(v));
}

void sample_bilinear(const Image& img, double fx, double fy, uint8_t* out) {
  const double cx = std::min(img.width - 1.0, std::max(0.0, fx));
  const double cy = std::min(img.height - 1.0, std::max(0.0, fy));
  const int x0 = static_cast<int>(std::floor(cx));
  const int y0 = static_cast<int>(std::floor(cy));
  const int x1 = std::min(img.width - 1, x0 + 1);
  const int y1 = std::min(img.height - 1, y0 + 1);
  const double wx = cx - x0;
  const double wy = cy - y0;
  for (int c = 0; c < img.channels; ++c) {
    const double v00 = img.pixel(x0, y0)[c];
    const double v10 = img.pixel(x1, y0)[c];
    const double v01 = img.pixel(x0, y1)[c];
    const double v11 = img.pixel(x1, y1)[c];
    const double top = v00 * (1 - wx) + v10 * wx;
    const double bottom = v01 * (1 - wx) + v11 * wx;
    out[c] = clamp_byte(top * (1 - wy) + bottom * wy);
  }
}

/// Integral image with (w+1)*(h+1) entries (int64 sums).
std::vector<int64_t> integral_image(const Image& gray) {
  const int w = gray.width;
  const int h = gray.height;
  std::vector<int64_t> integral(static_cast<size_t>(w + 1) * (h + 1), 0);
  for (int y = 0; y < h; ++y) {
    int64_t row_sum = 0;
    for (int x = 0; x < w; ++x) {
      row_sum += gray.data[static_cast<size_t>(y) * w + x];
      integral[static_cast<size_t>(y + 1) * (w + 1) + (x + 1)] =
          integral[static_cast<size_t>(y) * (w + 1) + (x + 1)] + row_sum;
    }
  }
  return integral;
}

inline int64_t rect_sum(const std::vector<int64_t>& integral, int w, int x0, int y0, int x1,
                        int y1) {
  const int stride = w + 1;
  return integral[static_cast<size_t>(y1) * stride + x1] -
         integral[static_cast<size_t>(y0) * stride + x1] -
         integral[static_cast<size_t>(y1) * stride + x0] +
         integral[static_cast<size_t>(y0) * stride + x0];
}

/// Box mean filter on grayscale returning doubles.
std::vector<double> box_mean(const Image& gray, int radius) {
  const int w = gray.width;
  const int h = gray.height;
  const auto integral = integral_image(gray);
  std::vector<double> out(static_cast<size_t>(w) * h, 0.0);
  for (int y = 0; y < h; ++y) {
    const int y0 = std::max(0, y - radius);
    const int y1 = std::min(h, y + radius + 1);
    for (int x = 0; x < w; ++x) {
      const int x0 = std::max(0, x - radius);
      const int x1 = std::min(w, x + radius + 1);
      const int64_t sum = rect_sum(integral, w, x0, y0, x1, y1);
      out[static_cast<size_t>(y) * w + x] =
          static_cast<double>(sum) / ((x1 - x0) * (y1 - y0));
    }
  }
  return out;
}

}  // namespace

Image rotate(const Image& img, double degrees_clockwise) {
  if (img.empty()) return {};
  const double normalized = std::fmod(degrees_clockwise, 360.0);
  if (std::abs(normalized) < 1e-9) return img.clone();
  const double rad = normalized * 3.14159265358979323846 / 180.0;
  const double c = std::cos(rad);
  const double s = std::sin(rad);

  // Rotate the four corners clockwise (y down) to find output bounds.
  const std::array<Point, 4> corners = {{{0, 0},
                                         {static_cast<double>(img.width), 0},
                                         {static_cast<double>(img.width),
                                          static_cast<double>(img.height)},
                                         {0, static_cast<double>(img.height)}}};
  double min_x = std::numeric_limits<double>::max();
  double min_y = std::numeric_limits<double>::max();
  double max_x = std::numeric_limits<double>::lowest();
  double max_y = std::numeric_limits<double>::lowest();
  for (const auto& p : corners) {
    const double rx = p.x * c - p.y * s;
    const double ry = p.x * s + p.y * c;
    min_x = std::min(min_x, rx);
    max_x = std::max(max_x, rx);
    min_y = std::min(min_y, ry);
    max_y = std::max(max_y, ry);
  }
  const int out_w = static_cast<int>(std::llround(max_x - min_x));
  const int out_h = static_cast<int>(std::llround(max_y - min_y));
  Image out(out_w, out_h, img.channels, 255);

  std::vector<uint8_t> px(static_cast<size_t>(img.channels));
  for (int y = 0; y < out_h; ++y) {
    for (int x = 0; x < out_w; ++x) {
      // Output pixel center -> rotated coordinates -> inverse rotate back to source.
      const double rx = (x + 0.5) + min_x;
      const double ry = (y + 0.5) + min_y;
      const double sx = rx * c + ry * s - 0.5;
      const double sy = -rx * s + ry * c - 0.5;
      if (sx < -0.5 || sy < -0.5 || sx > img.width - 0.5 || sy > img.height - 0.5) continue;
      sample_bilinear(img, sx, sy, px.data());
      std::copy(px.begin(), px.end(), out.pixel(x, y));
    }
  }
  return out;
}

Image crop(const Image& img, int x, int y, int w, int h) {
  if (img.empty()) return {};
  const int x0 = std::max(0, x);
  const int y0 = std::max(0, y);
  const int x1 = std::min(img.width, x + w);
  const int y1 = std::min(img.height, y + h);
  const int cw = x1 - x0;
  const int ch = y1 - y0;
  if (cw <= 0 || ch <= 0) return {};
  Image out(cw, ch, img.channels);
  for (int row = 0; row < ch; ++row) {
    const uint8_t* src = img.pixel(x0, y0 + row);
    uint8_t* dst = out.pixel(0, row);
    std::memcpy(dst, src, static_cast<size_t>(cw) * img.channels);
  }
  return out;
}

Image adjust_brightness_contrast(const Image& img, double brightness, double contrast) {
  if (img.empty()) return {};
  Image out = img.clone();
  const double offset = brightness * 255.0;
  for (auto& p : out.data) {
    const double v = (static_cast<double>(p) - 128.0) * contrast + 128.0 + offset;
    p = clamp_byte(v);
  }
  return out;
}

Image remove_shadows(const Image& gray, int window) {
  if (gray.empty()) return {};
  if (gray.channels != 1) return remove_shadows(to_gray(gray), window);
  const int radius = std::max(1, window / 2);
  const auto background = box_mean(gray, radius);
  Image out(gray.width, gray.height, 1);
  for (size_t i = 0; i < gray.pixel_count(); ++i) {
    const double bg = std::max(1.0, background[i]);
    const double v = static_cast<double>(gray.data[i]) / bg * 255.0;
    out.data[i] = clamp_byte(v);
  }
  return out;
}

Image median_denoise(const Image& gray) {
  if (gray.empty()) return {};
  Image out = gray.clone();
  const int c = gray.channels;
  std::array<uint8_t, 9> window{};
  for (int y = 1; y < gray.height - 1; ++y) {
    for (int x = 1; x < gray.width - 1; ++x) {
      for (int ch = 0; ch < c; ++ch) {
        int n = 0;
        for (int dy = -1; dy <= 1; ++dy) {
          for (int dx = -1; dx <= 1; ++dx) {
            window[static_cast<size_t>(n++)] = gray.pixel(x + dx, y + dy)[ch];
          }
        }
        std::nth_element(window.begin(), window.begin() + 4, window.end());
        out.pixel(x, y)[ch] = window[4];
      }
    }
  }
  return out;
}

Image unsharp_mask(const Image& gray, double amount) {
  if (gray.empty() || amount <= 0.0) return gray.clone();
  if (gray.channels != 1) return unsharp_mask(to_gray(gray), amount);
  const auto blurred = box_mean(gray, 2);
  Image out = gray.clone();
  for (size_t i = 0; i < gray.pixel_count(); ++i) {
    const double v = gray.data[i] + amount * (gray.data[i] - blurred[i]);
    out.data[i] = clamp_byte(v);
  }
  return out;
}

int otsu_threshold(const Image& gray) {
  if (gray.empty()) return 127;
  std::array<uint64_t, 256> hist{};
  for (uint8_t p : gray.data) ++hist[p];
  const double total = static_cast<double>(gray.pixel_count());
  double sum_all = 0.0;
  for (int i = 0; i < 256; ++i) sum_all += static_cast<double>(i) * hist[static_cast<size_t>(i)];

  double sum_bg = 0.0;
  double w_bg = 0.0;
  double best_var = -1.0;
  int best_thresh = 127;
  for (int t = 0; t < 256; ++t) {
    w_bg += hist[static_cast<size_t>(t)];
    if (w_bg <= 0.0) continue;
    const double w_fg = total - w_bg;
    if (w_fg <= 0.0) break;
    sum_bg += static_cast<double>(t) * hist[static_cast<size_t>(t)];
    const double mean_bg = sum_bg / w_bg;
    const double mean_fg = (sum_all - sum_bg) / w_fg;
    const double diff = mean_bg - mean_fg;
    const double var_between = w_bg * w_fg * diff * diff;
    if (var_between > best_var) {
      best_var = var_between;
      best_thresh = t;
    }
  }
  return best_thresh;
}

Image threshold(const Image& gray, int thresh) {
  if (gray.empty()) return {};
  Image out(gray.width, gray.height, 1);
  for (size_t i = 0; i < gray.pixel_count(); ++i) {
    out.data[i] = (gray.data[i] > thresh) ? 255 : 0;
  }
  return out;
}

Image adaptive_threshold(const Image& gray, int block_size, double c) {
  if (gray.empty()) return {};
  const Image src = gray.channels == 1 ? gray : to_gray(gray);
  int block = std::max(3, block_size | 1);
  const int radius = block / 2;
  const auto integral = integral_image(src);
  Image out(src.width, src.height, 1);
  for (int y = 0; y < src.height; ++y) {
    const int y0 = std::max(0, y - radius);
    const int y1 = std::min(src.height, y + radius + 1);
    for (int x = 0; x < src.width; ++x) {
      const int x0 = std::max(0, x - radius);
      const int x1 = std::min(src.width, x + radius + 1);
      const double mean = static_cast<double>(rect_sum(integral, src.width, x0, y0, x1, y1)) /
                          ((x1 - x0) * (y1 - y0));
      const uint8_t p = src.data[static_cast<size_t>(y) * src.width + x];
      out.data[static_cast<size_t>(y) * src.width + x] = (p > mean - c) ? 255 : 0;
    }
  }
  return out;
}

double estimate_skew_angle(const Image& gray_in, double max_degrees, double step) {
  if (gray_in.empty() || step <= 0.0) return 0.0;
  const Image gray = gray_in.channels == 1 ? gray_in : to_gray(gray_in);
  const int threshold_value = otsu_threshold(gray);
  std::vector<Point> ink;
  const int stride = std::max(1, (gray.width * gray.height) / 200000);
  for (int y = 0; y < gray.height; ++y) {
    for (int x = 0; x < gray.width; ++x) {
      if (gray.data[static_cast<size_t>(y) * gray.width + x] <= threshold_value) {
        if (((x + y) % stride) == 0) ink.push_back({static_cast<double>(x), static_cast<double>(y)});
      }
    }
  }
  if (ink.size() < 50) return 0.0;

  auto score_angle = [&](double deg) {
    const double rad = deg * 3.14159265358979323846 / 180.0;
    const double cs = std::cos(rad);
    const double sn = std::sin(rad);
    const int rows = static_cast<int>(gray.height + gray.width);
    std::vector<int> hist(static_cast<size_t>(rows), 0);
    for (const auto& p : ink) {
      const double yy = -p.x * sn + p.y * cs;
      int bin = static_cast<int>(std::lround(yy)) + gray.width / 2;
      bin = std::min(rows - 1, std::max(0, bin));
      ++hist[static_cast<size_t>(bin)];
    }
    double score = 0.0;
    for (int v : hist) score += static_cast<double>(v) * v;
    return score;
  };

  double best_angle = 0.0;
  double best_score = -1.0;
  for (double a = -max_degrees; a <= max_degrees + 1e-9; a += step) {
    const double s = score_angle(a);
    if (s > best_score) {
      best_score = s;
      best_angle = a;
    }
  }
  return best_angle;
}

Rect detect_content_bounds(const Image& gray_in, int padding) {
  if (gray_in.empty()) return {};
  const Image gray = gray_in.channels == 1 ? gray_in : to_gray(gray_in);
  const int t = otsu_threshold(gray);
  // Count ink per row/column to ignore isolated specks.
  std::vector<int> row_ink(static_cast<size_t>(gray.height), 0);
  std::vector<int> col_ink(static_cast<size_t>(gray.width), 0);
  for (int y = 0; y < gray.height; ++y) {
    for (int x = 0; x < gray.width; ++x) {
      if (gray.data[static_cast<size_t>(y) * gray.width + x] <= t) {
        ++row_ink[static_cast<size_t>(y)];
        ++col_ink[static_cast<size_t>(x)];
      }
    }
  }
  const int min_row = std::max(2, gray.width / 200);
  const int min_col = std::max(2, gray.height / 200);
  int top = -1, bottom = -1, left = -1, right = -1;
  for (int y = 0; y < gray.height; ++y) {
    if (row_ink[static_cast<size_t>(y)] >= min_row) {
      if (top < 0) top = y;
      bottom = y;
    }
  }
  for (int x = 0; x < gray.width; ++x) {
    if (col_ink[static_cast<size_t>(x)] >= min_col) {
      if (left < 0) left = x;
      right = x;
    }
  }
  if (top < 0 || left < 0 || right < left || bottom < top) return {};
  const int x0 = std::max(0, left - padding);
  const int y0 = std::max(0, top - padding);
  const int x1 = std::min(gray.width - 1, right + padding);
  const int y1 = std::min(gray.height - 1, bottom + padding);
  return {static_cast<double>(x0), static_cast<double>(y0), static_cast<double>(x1 - x0 + 1),
          static_cast<double>(y1 - y0 + 1)};
}

Image perspective_warp(const Image& img, const std::vector<Point>& quad, int out_width,
                       int out_height) {
  if (img.empty()) return {};
  if (quad.size() != 4) throw std::invalid_argument("perspective_warp needs 4 corner points");
  if (out_width <= 0 || out_height <= 0) throw std::invalid_argument("bad warp output size");

  // Solve homography mapping output rect corners -> source quad:
  //   dst (u,v) -> src (x,y), 8 unknowns h0..h7 (h8 = 1).
  const double u[4] = {0.0, static_cast<double>(out_width), static_cast<double>(out_width), 0.0};
  const double v[4] = {0.0, 0.0, static_cast<double>(out_height),
                       static_cast<double>(out_height)};
  double A[8][9] = {};
  for (int i = 0; i < 4; ++i) {
    const double x = quad[static_cast<size_t>(i)].x;
    const double y = quad[static_cast<size_t>(i)].y;
    // x = (h0*u + h1*v + h2) / (h6*u + h7*v + 1)
    A[2 * i][0] = u[i];
    A[2 * i][1] = v[i];
    A[2 * i][2] = 1.0;
    A[2 * i][6] = -u[i] * x;
    A[2 * i][7] = -v[i] * x;
    A[2 * i][8] = x;
    // y = (h3*u + h4*v + h5) / (h6*u + h7*v + 1)
    A[2 * i + 1][3] = u[i];
    A[2 * i + 1][4] = v[i];
    A[2 * i + 1][5] = 1.0;
    A[2 * i + 1][6] = -u[i] * y;
    A[2 * i + 1][7] = -v[i] * y;
    A[2 * i + 1][8] = y;
  }
  // Gaussian elimination with partial pivoting.
  for (int col = 0; col < 8; ++col) {
    int pivot = col;
    for (int r = col + 1; r < 8; ++r) {
      if (std::abs(A[r][col]) > std::abs(A[pivot][col])) pivot = r;
    }
    if (std::abs(A[pivot][col]) < 1e-12) throw std::runtime_error("degenerate perspective quad");
    if (pivot != col) {
      for (int c = col; c < 9; ++c) std::swap(A[pivot][c], A[col][c]);
    }
    for (int r = 0; r < 8; ++r) {
      if (r == col) continue;
      const double factor = A[r][col] / A[col][col];
      for (int c = col; c < 9; ++c) A[r][c] -= factor * A[col][c];
    }
  }
  double h[8];
  for (int i = 0; i < 8; ++i) h[i] = A[i][8] / A[i][i];

  Image out(out_width, out_height, img.channels);
  std::vector<uint8_t> px(static_cast<size_t>(img.channels));
  for (int y = 0; y < out_height; ++y) {
    for (int x = 0; x < out_width; ++x) {
      const double denom = h[6] * x + h[7] * y + 1.0;
      if (std::abs(denom) < 1e-12) continue;
      const double sx = (h[0] * x + h[1] * y + h[2]) / denom;
      const double sy = (h[3] * x + h[4] * y + h[5]) / denom;
      if (sx < 0 || sy < 0 || sx > img.width - 1 || sy > img.height - 1) {
        std::fill(px.begin(), px.end(), static_cast<uint8_t>(255));
      } else {
        sample_bilinear(img, sx, sy, px.data());
      }
      std::copy(px.begin(), px.end(), out.pixel(x, y));
    }
  }
  return out;
}

int detect_orientation(const Image& gray_in) {
  if (gray_in.empty()) return 0;
  const Image gray = gray_in.channels == 1 ? gray_in : to_gray(gray_in);
  const int t = otsu_threshold(gray);
  std::vector<int> row_ink(static_cast<size_t>(gray.height), 0);
  std::vector<int> col_ink(static_cast<size_t>(gray.width), 0);
  for (int y = 0; y < gray.height; ++y) {
    for (int x = 0; x < gray.width; ++x) {
      if (gray.data[static_cast<size_t>(y) * gray.width + x] <= t) {
        ++row_ink[static_cast<size_t>(y)];
        ++col_ink[static_cast<size_t>(x)];
      }
    }
  }
  auto variance = [](const std::vector<int>& v) {
    if (v.empty()) return 0.0;
    double mean = 0.0;
    for (int x : v) mean += x;
    mean /= static_cast<double>(v.size());
    double var = 0.0;
    for (int x : v) var += (x - mean) * (x - mean);
    return var / static_cast<double>(v.size());
  };
  const double row_var = variance(row_ink);
  const double col_var = variance(col_ink);
  // Horizontal text produces strong row-separation variance.
  return (col_var > row_var * 1.5) ? 90 : 0;
}

std::vector<Tile> plan_tiles(int width, int height, int max_side, int overlap) {
  if (width <= 0 || height <= 0) throw std::invalid_argument("bad page size");
  if (max_side <= 0) throw std::invalid_argument("max_side must be positive");
  overlap = std::max(0, std::min(overlap, max_side / 2));
  std::vector<Tile> tiles;
  if (width <= max_side && height <= max_side) {
    tiles.push_back({{0, 0, static_cast<double>(width), static_cast<double>(height)}, 0, 0});
    return tiles;
  }
  const int step = std::max(1, max_side - overlap);
  std::vector<int> xs, ys;
  for (int x = 0; x < width; x += step) {
    xs.push_back(x);
    if (x + max_side >= width) break;
  }
  for (int y = 0; y < height; y += step) {
    ys.push_back(y);
    if (y + max_side >= height) break;
  }
  int row = 0;
  for (int y : ys) {
    int col = 0;
    for (int x : xs) {
      const int w = std::min(max_side, width - x);
      const int h = std::min(max_side, height - y);
      tiles.push_back({{static_cast<double>(x), static_cast<double>(y), static_cast<double>(w),
                        static_cast<double>(h)},
                       row,
                       col});
      ++col;
    }
    ++row;
  }
  return tiles;
}

std::vector<Rect> merge_tile_boxes(const std::vector<Tile>& tiles,
                                   const std::vector<std::vector<ScoredBox>>& tile_boxes,
                                   double iou_threshold) {
  if (tiles.size() != tile_boxes.size()) {
    throw std::invalid_argument("tile_boxes must align with tiles");
  }
  std::vector<ScoredBox> all;
  for (size_t i = 0; i < tiles.size(); ++i) {
    for (const auto& b : tile_boxes[i]) {
      ScoredBox shifted;
      shifted.rect = {b.rect.x + tiles[i].rect.x, b.rect.y + tiles[i].rect.y, b.rect.w, b.rect.h};
      shifted.score = b.score;
      all.push_back(shifted);
    }
  }
  std::stable_sort(all.begin(), all.end(),
                   [](const ScoredBox& a, const ScoredBox& b) { return a.score > b.score; });
  std::vector<ScoredBox> kept;
  for (const auto& candidate : all) {
    bool duplicate = false;
    for (const auto& k : kept) {
      if (candidate.rect.iou(k.rect) >= iou_threshold) {
        duplicate = true;
        break;
      }
    }
    if (!duplicate) kept.push_back(candidate);
  }
  std::vector<Rect> out;
  out.reserve(kept.size());
  for (const auto& k : kept) out.push_back(k.rect);
  std::sort(out.begin(), out.end(), [](const Rect& a, const Rect& b) {
    if (std::abs(a.y - b.y) > 4.0) return a.y < b.y;
    return a.x < b.x;
  });
  return out;
}

namespace {

/// Affine equivalent of rotate(img, degrees) around the origin with bounds shifting.
Affine rotation_affine(int width, int height, double degrees_clockwise) {
  const double rad = std::fmod(degrees_clockwise, 360.0) * 3.14159265358979323846 / 180.0;
  const double c = std::cos(rad);
  const double s = std::sin(rad);
  const std::array<Point, 4> corners = {{{0, 0},
                                         {static_cast<double>(width), 0},
                                         {static_cast<double>(width),
                                          static_cast<double>(height)},
                                         {0, static_cast<double>(height)}}};
  double min_x = std::numeric_limits<double>::max();
  double min_y = std::numeric_limits<double>::max();
  for (const auto& p : corners) {
    min_x = std::min(min_x, p.x * c - p.y * s);
    min_y = std::min(min_y, p.x * s + p.y * c);
  }
  Affine m;
  m.a = c;
  m.b = s;
  m.c = -s;
  m.d = c;
  m.e = 0.5 * c - 0.5 * s - min_x - 0.5;
  m.f = 0.5 * s + 0.5 * c - min_y - 0.5;
  return m;
}

Affine compose_affine(const Affine& outer, const Affine& inner) {
  Affine r;
  r.a = outer.a * inner.a + outer.c * inner.b;
  r.b = outer.b * inner.a + outer.d * inner.b;
  r.c = outer.a * inner.c + outer.c * inner.d;
  r.d = outer.b * inner.c + outer.d * inner.d;
  r.e = outer.a * inner.e + outer.c * inner.f + outer.e;
  r.f = outer.b * inner.e + outer.d * inner.f + outer.f;
  return r;
}

}  // namespace

PreprocessResult preprocess(const Image& source, const PreprocessOptions& options) {
  if (source.empty()) return {};
  PreprocessResult result;
  Image work = options.grayscale ? to_gray(source) : source.clone();

  double deskew = 0.0;
  if (options.auto_deskew) {
    deskew = estimate_skew_angle(work);
    result.deskew_angle = deskew;
  }
  const double total_rotation = options.rotate_degrees - deskew;
  if (std::abs(total_rotation) > 1e-6) {
    const Affine r = rotation_affine(work.width, work.height, total_rotation);
    result.original_to_processed = compose_affine(r, result.original_to_processed);
    work = rotate(work, total_rotation);
  }

  if (options.remove_shadows) work = remove_shadows(work, options.shadow_window);
  if (std::abs(options.brightness) > 1e-9 || std::abs(options.contrast - 1.0) > 1e-9) {
    work = adjust_brightness_contrast(work, options.brightness, options.contrast);
  }
  if (options.denoise) work = median_denoise(work);
  if (options.sharpen_amount > 0.0) work = unsharp_mask(work, options.sharpen_amount);

  if (options.crop_to_content) {
    const Rect bounds = detect_content_bounds(work);
    if (!bounds.empty()) {
      Affine t;
      t.e = -bounds.x;
      t.f = -bounds.y;
      result.original_to_processed = compose_affine(t, result.original_to_processed);
      work = crop(work, static_cast<int>(bounds.x), static_cast<int>(bounds.y),
                  static_cast<int>(bounds.w), static_cast<int>(bounds.h));
      result.content_bounds = bounds;
    } else {
      result.content_bounds = {0, 0, static_cast<double>(work.width),
                               static_cast<double>(work.height)};
    }
  } else {
    result.content_bounds = {0, 0, static_cast<double>(work.width),
                             static_cast<double>(work.height)};
  }

  if (options.binarize) {
    if (options.adaptive_threshold) {
      work = adaptive_threshold(work, options.adaptive_block, options.adaptive_c);
    } else {
      work = threshold(to_gray(work), otsu_threshold(to_gray(work)));
    }
  }
  result.image = std::move(work);
  return result;
}

}  // namespace ocrpro::image
