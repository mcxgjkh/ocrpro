#include "layout/onnx_layout_detector.hpp"

#include <algorithm>
#include <cmath>

namespace ocrpro::layout {

namespace {

const std::vector<std::string> kLabels = {
    "abstract",       "algorithm",  "aside_text",     "chart",          "content",
    "display_formula", "doc_title", "figure_title",  "footer",         "footer_image",
    "footnote",       "formula_number", "header",    "header_image",   "image",
    "inline_formula", "number",     "paragraph_title", "reference",    "reference_content",
    "seal",           "table",      "text",           "vertical_text",  "vision_footnote",
};

}  // namespace

const std::vector<std::string>& OnnxLayoutDetector::labels() { return kLabels; }

std::string OnnxLayoutDetector::block_type_for_label(const std::string& label) {
  if (label == "doc_title" || label == "paragraph_title" || label == "figure_title") {
    return "heading";
  }
  if (label == "display_formula" || label == "inline_formula" || label == "formula_number") {
    return "formula";
  }
  if (label == "table") return "table";
  if (label == "image" || label == "chart" || label == "header_image" || label == "footer_image" ||
      label == "seal") {
    return "image";
  }
  if (label == "aside_text" || label == "footnote" || label == "vision_footnote") {
    return "annotation";
  }
  // text, content, abstract, reference, number, header, footer, vertical_text, algorithm
  return "paragraph";
}

std::unique_ptr<OnnxLayoutDetector> OnnxLayoutDetector::create(const OnnxLayoutConfig& config,
                                                               std::string* error) {
  if (config.model_path.empty()) {
    if (error) *error = "layout model_path is empty";
    return nullptr;
  }
  recognition::OnnxSessionConfig session_config;
  session_config.threads = config.intra_op_threads;
  session_config.provider = config.provider;
  session_config.allow_cpu_fallback = config.allow_cpu_fallback;
  session_config.warmup = false;  // multi-input graph: warmup needs a full input set
  std::string err;
  auto session = recognition::OnnxSession::create(config.model_path, session_config, &err);
  if (!session) {
    if (error) *error = err;
    return nullptr;
  }
  const auto inputs = session->inputs();
  const auto outputs = session->outputs();
  if (inputs.size() < 2 || outputs.empty()) {
    if (error) *error = "layout model needs image + shape inputs and a box output";
    return nullptr;
  }
  std::unique_ptr<OnnxLayoutDetector> detector(new OnnxLayoutDetector());
  detector->active_provider_ = session->active_provider();
  detector->fallback_reason_ = session->provider_fallback_reason();
  detector->session_ = std::move(session);
  detector->config_ = config;
  detector->model_id_ = config.model_id;
  // PaddleX DETR exports: image [N,3,S,S], im_shape [N,2], scale_factor [N,2].
  for (const auto& input : inputs) {
    if (input.shape.size() == 4) detector->image_input_ = input.name;
    else if (input.name.find("shape") != std::string::npos) detector->shape_input_ = input.name;
    else if (input.name.find("scale") != std::string::npos) detector->scale_input_ = input.name;
  }
  detector->boxes_output_ = outputs[0].name;
  if (detector->image_input_.empty() || detector->shape_input_.empty()) {
    if (error) *error = "layout model inputs not recognized (need image + im_shape)";
    return nullptr;
  }
  return detector;
}

std::vector<LayoutRegion> OnnxLayoutDetector::detect(const image::Image& image) const {
  std::vector<LayoutRegion> regions;
  if (!session_ || image.empty()) return regions;
  const int side = std::max(32, config_.target_size);
  const image::Image resized = image::resize(image, side, side);
  recognition::OnnxTensor input;
  input.shape = {1, 3, side, side};
  input.data.assign(static_cast<size_t>(3) * side * side, 0.0f);
  for (int c = 0; c < 3; ++c) {
    for (int y = 0; y < side; ++y) {
      for (int x = 0; x < side; ++x) {
        const uint8_t* px = resized.pixel(x, y);
        const int channel = std::min(c, resized.channels - 1);
        // inference.yml: mean 0 / std 1 with unit scaling (verified empirically).
        input.data[static_cast<size_t>(c) * side * side + static_cast<size_t>(y) * side + x] =
            static_cast<float>(px[channel]) / 255.0f;
      }
    }
  }
  recognition::OnnxTensor shape;
  shape.shape = {1, 2};
  shape.data = {static_cast<float>(image.height), static_cast<float>(image.width)};
  recognition::OnnxTensor scale;
  scale.shape = {1, 2};
  scale.data = {static_cast<float>(side) / static_cast<float>(image.height),
                static_cast<float>(side) / static_cast<float>(image.width)};

  recognition::OnnxTensor boxes;
  std::string error;
  // The session wrapper runs a single input; multi-input models are fed through a
  // dedicated path implemented in OnnxSession::run_multi.
  if (!session_->run_multi({{image_input_, input}, {shape_input_, shape}, {scale_input_, scale}},
                           boxes_output_, &boxes, &error)) {
    return regions;
  }
  if (boxes.shape.size() != 2 || boxes.shape[1] < 6) return regions;
  const int64_t rows = boxes.shape[0];
  const int64_t cols = boxes.shape[1];
  for (int64_t r = 0; r < rows; ++r) {
    const float* row = boxes.data.data() + r * cols;
    const double score = row[1];
    if (score < config_.score_threshold) continue;
    LayoutRegion region;
    const int label_index = static_cast<int>(row[0]);
    region.label = (label_index >= 0 && label_index < static_cast<int>(kLabels.size()))
                       ? kLabels[static_cast<size_t>(label_index)]
                       : "text";
    region.score = score;
    const double x0 = std::min(row[2], row[4]);
    const double y0 = std::min(row[3], row[5]);
    const double x1 = std::max(row[2], row[4]);
    const double y1 = std::max(row[3], row[5]);
    region.rect = {x0, y0, x1 - x0, y1 - y0};
    // Clamp to the page; models occasionally emit boxes slightly outside.
    region.rect.x = std::max(0.0, std::min(region.rect.x, static_cast<double>(image.width)));
    region.rect.y = std::max(0.0, std::min(region.rect.y, static_cast<double>(image.height)));
    region.rect.w = std::min(region.rect.w, static_cast<double>(image.width) - region.rect.x);
    region.rect.h = std::min(region.rect.h, static_cast<double>(image.height) - region.rect.y);
    if (region.rect.w <= 1.0 || region.rect.h <= 1.0) continue;
    regions.push_back(std::move(region));
  }
  std::sort(regions.begin(), regions.end(),
            [](const LayoutRegion& a, const LayoutRegion& b) { return a.score > b.score; });
  return regions;
}

}  // namespace ocrpro::layout
