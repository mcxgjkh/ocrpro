#include "detection/detector.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <queue>

#include "image/preprocess.hpp"

namespace ocrpro::detection {

namespace {

struct Component {
  int x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // inclusive bounds
  int area = 0;
  double cx = 0.0, cy = 0.0;
};

std::vector<Component> find_components(const image::Image& binary, int min_area) {
  const int w = binary.width;
  const int h = binary.height;
  std::vector<uint8_t> visited(static_cast<size_t>(w) * h, 0);
  std::vector<Component> comps;

  const int dx[8] = {-1, 0, 1, -1, 1, -1, 0, 1};
  const int dy[8] = {-1, -1, -1, 0, 0, 1, 1, 1};

  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      const size_t idx = static_cast<size_t>(y) * w + x;
      if (visited[idx] || binary.data[idx] != 0) continue;  // ink pixels are 0
      Component c;
      c.x0 = c.x1 = x;
      c.y0 = c.y1 = y;
      std::queue<std::pair<int, int>> q;
      q.push({x, y});
      visited[idx] = 1;
      while (!q.empty()) {
        const auto [px, py] = q.front();
        q.pop();
        ++c.area;
        c.cx += px;
        c.cy += py;
        c.x0 = std::min(c.x0, px);
        c.x1 = std::max(c.x1, px);
        c.y0 = std::min(c.y0, py);
        c.y1 = std::max(c.y1, py);
        for (int k = 0; k < 8; ++k) {
          const int nx = px + dx[k];
          const int ny = py + dy[k];
          if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
          const size_t nidx = static_cast<size_t>(ny) * w + nx;
          if (visited[nidx] || binary.data[nidx] != 0) continue;
          visited[nidx] = 1;
          q.push({nx, ny});
        }
      }
      if (c.area >= min_area) {
        c.cx /= c.area;
        c.cy /= c.area;
        comps.push_back(c);
      }
    }
  }
  return comps;
}

struct LineGroup {
  Rect box;
  int ink = 0;
  std::vector<Component> parts;
};

void absorb(LineGroup& line, const Component& c) {
  const Rect r{static_cast<double>(c.x0), static_cast<double>(c.y0),
               static_cast<double>(c.x1 - c.x0 + 1), static_cast<double>(c.y1 - c.y0 + 1)};
  line.box = line.box.united(r);
  line.ink += c.area;
  line.parts.push_back(c);
}

}  // namespace

std::vector<Point> rect_to_quad(const Rect& r) {
  return {{r.x, r.y}, {r.right(), r.y}, {r.right(), r.bottom()}, {r.x, r.bottom()}};
}

std::vector<DetectedRegion> ClassicalTextDetector::detect(
    const image::Image& image, const TextDetectorOptions& options) const {
  if (image.empty()) return {};
  const image::Image gray = image.channels == 1 ? image : image::to_gray(image);
  const image::Image binary = image::adaptive_threshold(gray, options.adaptive_block, options.adaptive_c);
  const int min_area = std::max(options.min_component_area,
                                options.min_component_height * options.min_component_height / 2);
  auto comps = find_components(binary, min_area);
  if (comps.empty()) return {};

  // Drop obvious noise: components much taller/wider than expected glyphs are usually
  // table borders or page frames and must not swallow text lines.
  const int max_dim = std::max(gray.width, gray.height);
  comps.erase(std::remove_if(comps.begin(), comps.end(),
                             [&](const Component& c) {
                               const int cw = c.x1 - c.x0 + 1;
                               const int ch = c.y1 - c.y0 + 1;
                               if (ch < options.min_component_height && cw < options.min_component_height)
                                 return true;
                               if (c.area < options.min_component_area) return true;
                               if (ch > max_dim / 2 || cw > max_dim / 2) return true;
                               // Long thin lines (borders, underlines, ruled paper) are not glyphs.
                               if (cw > 20 * ch && cw > 100) return true;
                               if (ch <= 2 && cw > 6 * ch) return true;
                               if (cw > 12 * ch && cw > 20) return true;
                               // Tall thin strokes (page borders, margin rules) are not glyphs.
                               if (ch > 12 * cw && ch > 20) return true;
                               return false;
                             }),
               comps.end());
  if (comps.empty()) return {};

  // Estimate a stable median glyph height. Using a fixed cluster radius based on it
  // avoids the cascading merges of the old growing-line-box heuristic on dense
  // real-world handwriting (where ascenders/descenders overlap neighbouring lines).
  // Estimate glyph height from substantial components only; real scans contain many
  // tiny noise specks that would otherwise skew the median down to a few pixels.
  std::vector<int> heights;
  heights.reserve(comps.size());
  for (const auto& c : comps) {
    const int ch = c.y1 - c.y0 + 1;
    if (c.area >= 20 && ch >= 6) heights.push_back(ch);
  }
  std::sort(heights.begin(), heights.end());
  double median_h = 18.0;
  if (!heights.empty()) {
    median_h = static_cast<double>(heights[heights.size() / 2]);
  }
  median_h = std::min(64.0, std::max(8.0, median_h));

  std::sort(comps.begin(), comps.end(), [](const Component& a, const Component& b) {
    if (std::abs(a.cy - b.cy) > 2.0) return a.cy < b.cy;
    return a.cx < b.cx;
  });

  struct RowCluster {
    double sum_cy = 0.0;
    int count = 0;
    std::vector<Component> parts;
  };
  std::vector<RowCluster> clusters;
  const double line_radius = median_h * 0.55;
  for (const auto& c : comps) {
    const double ch = c.y1 - c.y0 + 1.0;
    const double radius = ch < median_h * 0.4 ? median_h * 0.8 : line_radius;
    int best = -1;
    double best_dist = 1e18;
    // Clusters are ordered by insertion (roughly y); check all to keep it simple.
    for (size_t i = 0; i < clusters.size(); ++i) {
      const double mean = clusters[i].sum_cy / clusters[i].count;
      const double dist = std::abs(c.cy - mean);
      if (dist <= radius && dist < best_dist) {
        best_dist = dist;
        best = static_cast<int>(i);
      }
    }
    if (best < 0) {
      // Tiny distant specks do not start their own text rows.
      if (c.area < 12 && ch < 8) continue;
      RowCluster rc;
      rc.sum_cy = c.cy;
      rc.count = 1;
      rc.parts.push_back(c);
      clusters.push_back(std::move(rc));
    } else {
      auto& rc = clusters[static_cast<size_t>(best)];
      rc.sum_cy += c.cy;
      ++rc.count;
      rc.parts.push_back(c);
    }
  }

  std::vector<LineGroup> lines;
  for (auto& rc : clusters) {
    std::sort(rc.parts.begin(), rc.parts.end(),
              [](const Component& a, const Component& b) { return a.x0 < b.x0; });
    // Split a row into separate column segments on very large horizontal gaps.
    const double split_gap = std::max(60.0, median_h * 2.5);
    size_t i = 0;
    while (i < rc.parts.size()) {
      LineGroup lg;
      absorb(lg, rc.parts[i]);
      size_t j = i + 1;
      double right = rc.parts[i].x1 + 1.0;
      while (j < rc.parts.size()) {
        const double gap = rc.parts[j].x0 - right;
        if (gap > split_gap) break;
        absorb(lg, rc.parts[j]);
        right = std::max(right, rc.parts[j].x1 + 1.0);
        ++j;
      }
      lines.push_back(std::move(lg));
      i = j;
    }
  }

  std::vector<DetectedRegion> regions;
  for (const auto& lg : lines) {
    if (lg.box.h < 2.0 || lg.box.w < 2.0) continue;
    DetectedRegion r;
    // Small padding helps recognition models keep ascenders/descenders intact.
    const double pad = std::max(2.0, lg.box.h * 0.08);
    r.rect = {std::max(0.0, lg.box.x - pad), std::max(0.0, lg.box.y - pad),
              std::min(static_cast<double>(gray.width), lg.box.right() + pad) -
                  std::max(0.0, lg.box.x - pad),
              std::min(static_cast<double>(gray.height), lg.box.bottom() + pad) -
                  std::max(0.0, lg.box.y - pad)};
    const double fill = static_cast<double>(lg.ink) / std::max(1.0, r.rect.area());
    r.score = std::min(1.0, 0.35 + fill * 1.5 + std::min(1.0, lg.parts.size() / 10.0) * 0.3);
    r.quad = rect_to_quad(r.rect);
    regions.push_back(std::move(r));
  }

  // Post-pass: the greedy grouping above can split one visual line into word-sized
  // fragments when glyph heights vary (descenders, apostrophes, mixed CJK/Latin).
  // Merge fragments that share a baseline and are separated by a normal word gap.
  // Merging is deliberately conservative to avoid chaining ruled lines / specks into a
  // page-sized box on real scans.
  auto gap_x = [](const Rect& a, const Rect& b) {
    if (a.x > b.right()) return a.x - b.right();
    if (b.x > a.right()) return b.x - a.right();
    return 0.0;
  };
  bool changed = true;
  while (changed) {
    changed = false;
    std::sort(regions.begin(), regions.end(), [](const DetectedRegion& a, const DetectedRegion& b) {
      if (std::abs(a.rect.y - b.rect.y) > std::min(a.rect.h, b.rect.h) * 0.5) return a.rect.y < b.rect.y;
      return a.rect.x < b.rect.x;
    });
    for (size_t i = 0; i < regions.size() && !changed; ++i) {
      for (size_t j = i + 1; j < regions.size(); ++j) {
        const Rect& a = regions[i].rect;
        const Rect& b = regions[j].rect;
        const double min_h = std::min(a.h, b.h);
        const double max_h = std::max(a.h, b.h);
        const double gap = gap_x(a, b);
        bool merge = false;
        if (min_h < max_h * 0.55) {
          // Absorb a small fragment (thin '=' bar, punctuation mark, stray speck) only
          // when its centre lies inside the taller line's vertical band and it sits
          // close horizontally (relative to the tall line's height).
          const Rect& big = a.h >= b.h ? a : b;
          const Rect& small = a.h >= b.h ? b : a;
          const double cy = small.center_y();
          if (cy >= big.y && cy <= big.bottom() && gap <= big.h * 0.9 &&
              small.w <= big.w + big.h) {
            merge = true;
          }
        } else {
          const double overlap_y = std::min(a.bottom(), b.bottom()) - std::max(a.y, b.y);
          const double center_dy = std::abs(a.center_y() - b.center_y());
          if (overlap_y >= min_h * 0.6 && center_dy <= min_h * 0.45 && gap <= max_h * 0.85) {
            merge = true;
          }
        }
        if (!merge) continue;
        Rect merged = a.united(b);
        // A single merge may not grow the width by more than a word-like multiple of
        // the line height; this blocks slow horizontal chaining across the page.
        if (merged.w > std::max(a.w, b.w) + max_h * 3.0 && gap > max_h * 0.6) continue;
        regions[i].rect = merged;
        regions[i].score = std::max(regions[i].score, regions[j].score);
        regions[i].quad = rect_to_quad(merged);
        regions.erase(regions.begin() + static_cast<long>(j));
        changed = true;
        break;
      }
    }
  }

  // Final size gate after fragment merging (thin "=" bars may form tiny regions that
  // are absorbed into their text line above; anything still tiny is noise).
  regions.erase(std::remove_if(regions.begin(), regions.end(),
                               [&](const DetectedRegion& r) {
                                 return r.rect.h < options.min_line_height ||
                                        r.rect.w < options.min_line_width;
                               }),
                regions.end());
  std::sort(regions.begin(), regions.end(), [](const DetectedRegion& a, const DetectedRegion& b) {
    if (std::abs(a.rect.y - b.rect.y) > std::min(a.rect.h, b.rect.h) * 0.5) return a.rect.y < b.rect.y;
    return a.rect.x < b.rect.x;
  });
  return regions;
}

}  // namespace ocrpro::detection
