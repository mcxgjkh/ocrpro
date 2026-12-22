#pragma once

#include <memory>
#include <string>
#include <vector>

#include "core/types.hpp"
#include "image/image.hpp"

namespace ocrpro::detection {

struct TextDetectorOptions {
  int adaptive_block = 31;
  double adaptive_c = 10.0;
  /// Components smaller than this (px) are treated as noise.
  int min_component_height = 2;
  int min_component_area = 3;
  /// Maximum horizontal gap between components of the same line, relative to line height.
  double max_gap_ratio = 1.5;
  /// Text lines shorter than this (px) are dropped.
  int min_line_height = 8;
  int min_line_width = 6;
};

struct DetectedRegion {
  Rect rect;
  double score = 0.0;
  /// Four corners (tl, tr, br, bl); equals axis-aligned box when not rotated.
  std::vector<Point> quad;
};

/// Result of a single detect() call. `error` is non-empty when the call failed at
/// the runtime level; this is bound to the call so concurrent pages never observe
/// another page's error state.
struct DetectResult {
  std::vector<DetectedRegion> regions;
  std::string error;
};

/// Pluggable text detection interface. ML backends (e.g. DBNet via ONNX/Paddle)
/// implement the same interface so the pipeline never depends on a concrete runtime.
class ITextDetector {
 public:
  virtual ~ITextDetector() = default;
  virtual std::string id() const = 0;
  virtual std::vector<DetectedRegion> detect(const image::Image& image,
                                             const TextDetectorOptions& options) const = 0;
  /// Call-scoped variant that also returns this call's runtime error. Implementations
  /// that can fail per call (e.g. ONNX Runtime) override it and must be thread-safe
  /// for concurrent detect_checked() calls on the same instance.
  virtual DetectResult detect_checked(const image::Image& image,
                                      const TextDetectorOptions& options) const {
    DetectResult result;
    result.regions = detect(image, options);
    result.error = last_error();
    return result;
  }
  /// Non-empty when the last detect() call failed at the runtime level (e.g. execution
  /// provider error). Callers must treat this as an error, never as "no text found".
  /// Prefer detect_checked() when pages may be processed concurrently.
  virtual std::string last_error() const { return {}; }
};

/// Classical connected-components + line-grouping detector. It is fully offline,
/// dependency free, and works reasonably for clean scanned notes; it is the baseline
/// that ML detectors are compared against in docs/evaluation/OCR_EVALUATION.md.
class ClassicalTextDetector : public ITextDetector {
 public:
  std::string id() const override { return "classical-cc-v1"; }
  std::vector<DetectedRegion> detect(const image::Image& image,
                                     const TextDetectorOptions& options) const override;
};

/// Helper: axis-aligned quad for a rect.
std::vector<Point> rect_to_quad(const Rect& r);

}  // namespace ocrpro::detection
