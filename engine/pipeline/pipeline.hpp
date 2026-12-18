#pragma once

#include <memory>
#include <string>
#include <vector>

#include "confidence/calibration.hpp"
#include "detection/detector.hpp"
#include "document/odm.hpp"
#include "image/preprocess.hpp"
#include "interfaces/recognition.hpp"
#include "layout/layout_analyzer.hpp"

namespace ocrpro::pipeline {

struct ModelBinding {
  std::shared_ptr<recognition::IRecognitionEngine> primary;
  /// Optional professional model invoked only for unstable regions (cascade).
  std::shared_ptr<recognition::IRecognitionEngine> secondary;
};

struct PipelineConfig {
  image::PreprocessOptions preprocess;
  detection::TextDetectorOptions detector;
  layout::LayoutOptions layout;
  confidence::Thresholds thresholds;
  confidence::Calibrator calibrator{};
  /// Below this raw confidence a region is re-run with the secondary model.
  double cascade_trigger_confidence = 0.80;
  bool enable_tiling = true;
  int max_tile_side = 1600;
  int tile_overlap = 64;
  bool run_layout = true;
  std::string language_hint;
};

struct PipelineStats {
  int regions = 0;
  int primary_calls = 0;
  int cascade_calls = 0;
  int primary_failures = 0;
};

/// Orchestrates preprocess -> detect (tiled for large pages) -> recognize
/// (with optional cascade) -> layout -> confidence calibration -> ODM page.
class OcrPipeline {
 public:
  OcrPipeline(PipelineConfig config, ModelBinding models,
              std::shared_ptr<detection::ITextDetector> detector = nullptr);

  /// Process one image and return a fully structured page. Node coordinates are
  /// mapped back to the original image space even when preprocessing rotated or
  /// cropped the working copy.
  odm::Page process_page(const image::Image& original, int page_index,
                         const std::string& original_image = "",
                         const std::string& processed_image = "",
                         PipelineStats* stats = nullptr) const;

  /// Convenience wrapper that builds a single-page document and applies calibration.
  odm::Document process_image(const image::Image& original, const std::string& title = "",
                              const std::string& original_image = "",
                              const std::string& processed_image = "",
                              PipelineStats* stats = nullptr) const;

  const PipelineConfig& config() const { return config_; }

 private:
  PipelineConfig config_;
  ModelBinding models_;
  std::shared_ptr<detection::ITextDetector> detector_;
};

}  // namespace ocrpro::pipeline
