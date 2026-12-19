#include "recognition/onnx_text_detector.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "image/image.hpp"
#include "core/errors.hpp"

namespace ocrpro::recognition {

namespace {

/// Never shrink the detection input below this side when retrying after OOM.
constexpr int kOomMinDetectionSide = 1024;

int round_to_multiple_of_32(double value) {
  const int rounded = static_cast<int>(std::lround(value / 32.0)) * 32;
  return std::max(32, rounded);
}

}  // namespace

std::unique_ptr<OnnxTextDetector> OnnxTextDetector::create(const OnnxDetectorConfig& config,
                                                           std::string* error) {
  if (config.model_path.empty()) {
    if (error) *error = "detector model_path is empty";
    return nullptr;
  }
  std::string err;
  OnnxSessionConfig session_config;
  session_config.threads = config.intra_op_threads;
  session_config.disable_cpu_mem_arena = config.low_memory;
  session_config.disable_mem_pattern = config.low_memory;
  session_config.provider = config.provider;
  session_config.allow_cpu_fallback = config.allow_cpu_fallback;
  session_config.warmup = config.warmup;
  session_config.log_severity_level = config.log_severity_level;
  session_config.profile_prefix = config.profile_prefix;
  if (config.warmup && config.warmup_side > 0) {
    session_config.warmup_shape = {1, 3, config.warmup_side, config.warmup_side};
  }
  auto session = OnnxSession::create(config.model_path, session_config, &err);
  if (!session) {
    if (error) *error = err;
    return nullptr;
  }
  const auto inputs = session->inputs();
  const auto outputs = session->outputs();
  if (inputs.empty() || outputs.empty()) {
    if (error) *error = "detector model has no inputs/outputs";
    return nullptr;
  }
  std::unique_ptr<OnnxTextDetector> detector(new OnnxTextDetector());
  detector->active_provider_ = session->active_provider();
  detector->provider_fallback_reason_ = session->provider_fallback_reason();
  detector->session_ = std::move(session);
  detector->input_name_ = inputs[0].name;
  detector->output_name_ = outputs[0].name;
  detector->model_id_ = config.model_id;
  detector->config_ = config;
  return detector;
}

ExecutionProvider OnnxTextDetector::active_provider() const { return active_provider_; }

const std::string& OnnxTextDetector::provider_fallback_reason() const {
  return provider_fallback_reason_;
}

std::vector<detection::DetectedRegion> OnnxTextDetector::detect(
    const image::Image& image, const detection::TextDetectorOptions& options) const {
  return detect_checked(image, options).regions;
}

detection::DetectResult OnnxTextDetector::detect_checked(
    const image::Image& image, const detection::TextDetectorOptions&) const {
  detection::DetectResult result;
  auto& regions = result.regions;
  if (image.empty() || !session_) return result;

  const int orig_w = image.width;
  const int orig_h = image.height;
  // limit_type=min: upscale shorter side to limit_side_len; never downscale here.
  double ratio = 1.0;
  const int min_side = std::min(orig_w, orig_h);
  if (min_side < config_.limit_side_len && min_side > 0) {
    ratio = static_cast<double>(config_.limit_side_len) / static_cast<double>(min_side);
  }
  const double base_w = orig_w * ratio;
  const double base_h = orig_h * ratio;

  image::Image rgb = image;
  if (rgb.channels == 1) {
    image::Image converted(rgb.width, rgb.height, 3);
    for (size_t i = 0; i < rgb.pixel_count(); ++i) {
      converted.data[i * 3] = converted.data[i * 3 + 1] = converted.data[i * 3 + 2] = rgb.data[i];
    }
    rgb = std::move(converted);
  } else if (rgb.channels == 4) {
    image::Image converted(rgb.width, rgb.height, 3);
    for (size_t i = 0; i < rgb.pixel_count(); ++i) {
      converted.data[i * 3] = rgb.data[i * 4];
      converted.data[i * 3 + 1] = rgb.data[i * 4 + 1];
      converted.data[i * 3 + 2] = rgb.data[i * 4 + 2];
    }
    rgb = std::move(converted);
  }
  OnnxTensor output;
  std::string error;
  int max_side = config_.max_side_len;
  for (int attempt = 0; attempt < 2; ++attempt) {
    double desired_w = base_w;
    double desired_h = base_h;
    if (max_side > 0) {
      const double longest = std::max(desired_w, desired_h);
      if (longest > max_side) {
        const double shrink = max_side / longest;
        desired_w *= shrink;
        desired_h *= shrink;
      }
    }
    const int model_w = std::min(4096, round_to_multiple_of_32(desired_w));
    const int model_h = std::min(4096, round_to_multiple_of_32(desired_h));
    const image::Image resized = image::resize(rgb, model_w, model_h);
    OnnxTensor input;
    input.shape = {1, 3, model_h, model_w};
    input.data.resize(static_cast<size_t>(3) * model_h * model_w);
    for (int c = 0; c < 3; ++c) {
      for (int y = 0; y < model_h; ++y) {
        for (int x = 0; x < model_w; ++x) {
          input.data[static_cast<size_t>(c) * model_h * model_w + static_cast<size_t>(y) * model_w + x] =
              static_cast<float>(resized.pixel(x, y)[c]) / 127.5f - 1.0f;
        }
      }
    }
    output = OnnxTensor{};
    error.clear();
    if (session_->run(input_name_, input, output_name_, &output, &error)) break;
    // OOM handling (plan task 5): retry once with a smaller detection input because
    // activation memory scales with the input area. Other failures are reported as-is.
    const double longest_side = std::max(base_w, base_h);
    const int current_limit = max_side > 0 ? max_side : static_cast<int>(longest_side);
    if (attempt == 0 && core::is_out_of_memory_error(error) &&
        current_limit > kOomMinDetectionSide) {
      max_side = std::max(kOomMinDetectionSide, current_limit / 2);
      continue;
    }
    // A runtime failure (provider error/OOM/etc.) must never look like "no text found".
    result.error = error.empty() ? "onnx detection run failed" : error;
    return result;
  }
  if (output.shape.size() != 4 || output.shape[1] != 1) {
    result.error = "unexpected detection output shape";
    return result;
  }
  const int map_h = static_cast<int>(output.shape[2]);
  const int map_w = static_cast<int>(output.shape[3]);
  if (map_h <= 0 || map_w <= 0 ||
      static_cast<size_t>(map_h) * map_w > output.data.size()) {
    result.error = "unexpected detection output size";
    return result;
  }

  std::vector<uint8_t> mask(static_cast<size_t>(map_h) * map_w, 0);
  for (int y = 0; y < map_h; ++y) {
    for (int x = 0; x < map_w; ++x) {
      const size_t idx = static_cast<size_t>(y) * map_w + x;
      if (output.data[idx] > config_.thresh) mask[idx] = 1;
    }
  }
  // Binary dilation (2x2) to connect broken strokes.
  std::vector<uint8_t> dilated(static_cast<size_t>(map_h) * map_w, 0);
  for (int y = 0; y < map_h; ++y) {
    for (int x = 0; x < map_w; ++x) {
      if (!mask[static_cast<size_t>(y) * map_w + x]) continue;
      for (int dy = 0; dy < 2; ++dy) {
        for (int dx = 0; dx < 2; ++dx) {
          const int nx = x + dx;
          const int ny = y + dy;
          if (nx < map_w && ny < map_h) dilated[static_cast<size_t>(ny) * map_w + nx] = 1;
        }
      }
    }
  }

  std::vector<uint8_t> visited(static_cast<size_t>(map_h) * map_w, 0);
  std::vector<int> stack;
  for (int start_y = 0; start_y < map_h; ++start_y) {
    for (int start_x = 0; start_x < map_w; ++start_x) {
      const size_t start_idx = static_cast<size_t>(start_y) * map_w + start_x;
      if (!dilated[start_idx] || visited[start_idx]) continue;
      int min_x = start_x, max_x = start_x, min_y = start_y, max_y = start_y;
      int count = 0;
      double sum_prob = 0.0;
      stack.clear();
      stack.push_back(static_cast<int>(start_idx));
      visited[start_idx] = 1;
      while (!stack.empty()) {
        const int idx = stack.back();
        stack.pop_back();
        const int y = idx / map_w;
        const int x = idx % map_w;
        ++count;
        const int prob_idx = y * map_w + x;
        sum_prob += output.data[static_cast<size_t>(prob_idx)];
        min_x = std::min(min_x, x);
        max_x = std::max(max_x, x);
        min_y = std::min(min_y, y);
        max_y = std::max(max_y, y);
        for (int dy = -1; dy <= 1; ++dy) {
          for (int dx = -1; dx <= 1; ++dx) {
            if (dx == 0 && dy == 0) continue;
            const int nx = x + dx;
            const int ny = y + dy;
            if (nx < 0 || ny < 0 || nx >= map_w || ny >= map_h) continue;
            const size_t nidx = static_cast<size_t>(ny) * map_w + nx;
            if (dilated[nidx] && !visited[nidx]) {
              visited[nidx] = 1;
              stack.push_back(static_cast<int>(nidx));
            }
          }
        }
      }
      const int bw = max_x - min_x + 1;
      const int bh = max_y - min_y + 1;
      if (count < 9 || bw < 3 || bh < 3) continue;
      const double mean_prob = sum_prob / count;
      if (mean_prob < config_.box_thresh) continue;

      // Map back to original image coordinates and expand slightly for recognition.
      const double sx = static_cast<double>(orig_w) / map_w;
      const double sy = static_cast<double>(orig_h) / map_h;
      double x0 = min_x * sx;
      double y0 = min_y * sy;
      double x1 = (max_x + 1) * sx;
      double y1 = (max_y + 1) * sy;
      const double expand = config_.box_expand * (y1 - y0);
      x0 -= expand;
      y0 -= expand * 0.6;
      x1 += expand;
      y1 += expand * 0.6;
      x0 = std::max(0.0, x0);
      y0 = std::max(0.0, y0);
      x1 = std::min(static_cast<double>(orig_w), x1);
      y1 = std::min(static_cast<double>(orig_h), y1);
      if (x1 - x0 < 4.0 || y1 - y0 < 4.0) continue;

      detection::DetectedRegion region;
      region.rect = {x0, y0, x1 - x0, y1 - y0};
      region.score = mean_prob;
      region.quad = detection::rect_to_quad(region.rect);
      regions.push_back(std::move(region));
    }
  }
  std::sort(regions.begin(), regions.end(),
            [](const detection::DetectedRegion& a, const detection::DetectedRegion& b) {
              if (std::abs(a.rect.y - b.rect.y) > std::min(a.rect.h, b.rect.h) * 0.5)
                return a.rect.y < b.rect.y;
              return a.rect.x < b.rect.x;
            });
  return result;
}

}  // namespace ocrpro::recognition
