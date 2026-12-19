#pragma once

#include <memory>
#include <string>
#include <vector>

#include "detection/detector.hpp"
#include "recognition/onnx_runtime.hpp"

namespace ocrpro::recognition {

struct OnnxDetectorConfig {
  std::string model_path;     // PP-OCRv4 det ONNX (DBNet output probability map)
  int intra_op_threads = 0;
  double thresh = 0.3;        // probability map binarization threshold
  double box_thresh = 0.5;    // minimum mean probability inside a box
  double box_expand = 0.28;   // expand each side by this fraction of box height (tuned on real notes; was 0.08)
  int limit_side_len = 736;   // upscale so the shorter side reaches this (limit_type=min)
  /// Downscale the detector input so its longer side does not exceed this value
  /// (0 = only the 4096 hard cap). Cuts DBNet activation memory on large pages.
  int max_side_len = 2048;
  /// Disable ORT CPU arena / memory pattern for lower retained peak RSS.
  bool low_memory = true;
  /// Requested execution provider; CPU is used (and reported) when unavailable.
  ExecutionProvider provider = ExecutionProvider::Cpu;
  /// When false, creation fails instead of falling back to CPU.
  bool allow_cpu_fallback = true;
  /// Run one dummy inference after session creation (first-page latency). The shape
  /// must satisfy the model's minimum input size (640x640 verified for PP-OCRv6 det).
  bool warmup = true;
  int warmup_side = 640;
  std::string model_id = "ppocrv4-onnx-det";
  /// ORT diagnostics (see OnnxSessionConfig): -1 = default log level; >=0 sets it.
  int log_severity_level = -1;
  /// Non-empty enables ORT profiling with this file prefix (written when sessions end).
  std::string profile_prefix;
};

/// Native PP-OCRv4 DBNet text detector built on the dynamic ONNX Runtime session.
/// Implements ITextDetector so OcrPipeline can use it on Android/Windows/desktop.
class OnnxTextDetector : public detection::ITextDetector {
 public:
  static std::unique_ptr<OnnxTextDetector> create(const OnnxDetectorConfig& config,
                                                  std::string* error = nullptr);

  std::string id() const override { return model_id_; }
  /// Call-scoped result: the error belongs to this call only (thread-safe for
  /// concurrent page processing on a shared detector).
  detection::DetectResult detect_checked(
      const image::Image& image, const detection::TextDetectorOptions& options) const override;
  /// Provider actually used by the loaded session (never the requested one).
  ExecutionProvider active_provider() const;
  const std::string& provider_fallback_reason() const;
  std::vector<detection::DetectedRegion> detect(
      const image::Image& image, const detection::TextDetectorOptions& options) const override;

 private:
  OnnxTextDetector() = default;
  std::shared_ptr<OnnxSession> session_;
  std::string input_name_;
  std::string output_name_;
  std::string model_id_;
  OnnxDetectorConfig config_;
  ExecutionProvider active_provider_ = ExecutionProvider::Cpu;
  std::string provider_fallback_reason_;
};

}  // namespace ocrpro::recognition
