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
  double box_expand = 0.08;   // expand each side by this fraction of box height
  int limit_side_len = 736;   // upscale so the shorter side reaches this (limit_type=min)
  std::string model_id = "ppocrv4-onnx-det";
};

/// Native PP-OCRv4 DBNet text detector built on the dynamic ONNX Runtime session.
/// Implements ITextDetector so OcrPipeline can use it on Android/Windows/desktop.
class OnnxTextDetector : public detection::ITextDetector {
 public:
  static std::unique_ptr<OnnxTextDetector> create(const OnnxDetectorConfig& config,
                                                  std::string* error = nullptr);

  std::string id() const override { return model_id_; }
  std::vector<detection::DetectedRegion> detect(
      const image::Image& image, const detection::TextDetectorOptions& options) const override;

 private:
  OnnxTextDetector() = default;
  std::shared_ptr<OnnxSession> session_;
  std::string input_name_;
  std::string output_name_;
  std::string model_id_;
  OnnxDetectorConfig config_;
};

}  // namespace ocrpro::recognition
