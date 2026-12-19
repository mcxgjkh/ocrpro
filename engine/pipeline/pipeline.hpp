#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "confidence/calibration.hpp"
#include "detection/detector.hpp"
#include "document/odm.hpp"
#include "image/preprocess.hpp"
#include "interfaces/recognition.hpp"
#include "language/language_router.hpp"
#include "layout/layout_analyzer.hpp"
#include "layout/onnx_layout_detector.hpp"

namespace ocrpro::pipeline {

struct ModelBinding {
  std::shared_ptr<recognition::IRecognitionEngine> primary;
  /// Optional professional model invoked only for unstable regions (cascade).
  std::shared_ptr<recognition::IRecognitionEngine> secondary;
  /// Optional language-specialized models keyed by "zh" | "en" | "mixed" (plan 3.4).
  /// The router only uses an entry when the recognized script supports it, so a
  /// specialized model is never forced onto the wrong script.
  std::map<std::string, std::shared_ptr<recognition::IRecognitionEngine>> language_models;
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
  /// Re-run regions with a language-specialized model when one is bound.
  bool enable_language_routing = true;
  /// Optional neural layout model. When set, block typing comes from the network and
  /// the geometric analyzer is only used as a fallback for unassigned nodes.
  std::shared_ptr<layout::OnnxLayoutDetector> layout_detector;
  /// Regions per recognition session call (1 = one call per region). Batching is only
  /// used when the backend reports supports_batch(). Default 1: on CPU batching is not
  /// faster and needs more memory (measured on the real sample), while on GPU it is the
  /// main throughput lever and must be validated for accuracy before enabling.
  int recognition_batch_size = 1;
  /// Classical (non-neural) detection is an explicit opt-in for baselines, tests and
  /// offline fallback. The pipeline never silently substitutes it for a neural detector.
  bool allow_classical_detector = false;
};

struct PipelineStats {
  int regions = 0;
  int primary_calls = 0;
  int cascade_calls = 0;
  int primary_failures = 0;
  int language_routed = 0;
  int language_disagreements = 0;
};

/// Orchestrates preprocess -> detect (tiled for large pages) -> recognize
/// (with optional cascade) -> layout -> confidence calibration -> ODM page.
class OcrPipeline {
 public:
  /// `detector` must be a neural detector (e.g. OnnxTextDetector). Passing nullptr is
  /// only allowed when `config.allow_classical_detector` is true; otherwise the
  /// constructor throws instead of silently degrading to the classical detector.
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

 public:
  /// Id of the detector actually used for every page (recorded in ODM node metadata).
  std::string detector_id() const;
  /// Fills `doc.engine_info` with the engines that really ran (never the requested ones).
  void fill_engine_info(odm::Document& doc) const;
};

/// Bounded worker pool over pages (plan 6.3: async/pipelined page processing).
/// `threads == 1` runs sequentially. Output order always follows `image_paths`.
/// Throws the first page error after all workers stop.
std::vector<odm::Page> process_pages(const OcrPipeline& pipeline,
                                     const std::vector<std::string>& image_paths, int threads,
                                     std::vector<PipelineStats>* stats_per_page = nullptr);

}  // namespace ocrpro::pipeline
