#pragma once

#include <memory>
#include <string>
#include <vector>

#include "core/types.hpp"
#include "image/image.hpp"
#include "recognition/onnx_runtime.hpp"

namespace ocrpro::layout {

/// One layout element predicted by the neural layout model.
struct LayoutRegion {
  std::string label;   // model label, e.g. "text", "doc_title", "table"
  double score = 0.0;
  Rect rect;           // original-image pixel coordinates
};

struct OnnxLayoutConfig {
  std::string model_path;      // PP-DocLayoutV3 style ONNX (DETR, 800x800 input)
  int intra_op_threads = 0;
  /// Input side length the model was exported with (inference.yml target_size).
  int target_size = 800;
  double score_threshold = 0.35;
  recognition::ExecutionProvider provider = recognition::ExecutionProvider::Cpu;
  bool allow_cpu_fallback = true;
  bool warmup = true;
  std::string model_id = "pp-doclayoutv3-onnx";
};

/// Neural document layout detector (plan 4.1). Geometry rules may still compute the
/// reading order, but block typing comes from the network.
class OnnxLayoutDetector {
 public:
  static std::unique_ptr<OnnxLayoutDetector> create(const OnnxLayoutConfig& config,
                                                    std::string* error = nullptr);

  std::string id() const { return model_id_; }
  recognition::ExecutionProvider active_provider() const { return active_provider_; }
  const std::string& provider_fallback_reason() const { return fallback_reason_; }

  std::vector<LayoutRegion> detect(const image::Image& image) const;

  /// Maps a model label to an ODM block type name ("heading"/"paragraph"/...).
  static std::string block_type_for_label(const std::string& label);
  /// Label list of the exported model (index = class id).
  static const std::vector<std::string>& labels();

 private:
  OnnxLayoutDetector() = default;
  std::shared_ptr<recognition::OnnxSession> session_;
  std::string image_input_;
  std::string shape_input_;
  std::string scale_input_;
  std::string boxes_output_;
  std::string model_id_;
  OnnxLayoutConfig config_;
  recognition::ExecutionProvider active_provider_ = recognition::ExecutionProvider::Cpu;
  std::string fallback_reason_;
};

}  // namespace ocrpro::layout
