#include "recognition/onnx_recognition_engine.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>

#include "image/image.hpp"
#include "image/preprocess.hpp"

namespace ocrpro::recognition {

std::vector<std::string> build_ppocr_alphabet(const std::string& block) {
  std::vector<std::string> alphabet;
  alphabet.emplace_back("blank");
  std::istringstream stream(block);
  std::string line;
  while (std::getline(stream, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (!line.empty()) alphabet.push_back(line);
  }
  alphabet.emplace_back(" ");
  return alphabet;
}

CtcDecodeResult decode_ctc_greedy(const float* data, int64_t time_steps, int64_t classes,
                                  const std::vector<std::string>& alphabet) {
  CtcDecodeResult result;
  if (!data || time_steps <= 0 || classes <= 0 ||
      static_cast<int64_t>(alphabet.size()) != classes) {
    return result;
  }
  std::string text;
  double confidence_sum = 0.0;
  int kept = 0;
  int previous = 0;  // blank
  for (int64_t t = 0; t < time_steps; ++t) {
    const float* row = data + t * classes;
    // PP-OCR rec models output softmax probabilities already; tolerate raw logits too:
    // if the row looks like a probability distribution use it directly, else softmax.
    bool looks_like_prob = true;
    double row_sum = 0.0;
    int best_index = 0;
    float best_value = row[0];
    for (int64_t c = 0; c < classes; ++c) {
      if (row[c] < -1e-4f || row[c] > 1.0001f) looks_like_prob = false;
      row_sum += row[c];
      if (row[c] > best_value) {
        best_value = row[c];
        best_index = static_cast<int>(c);
      }
    }
    double prob = 0.0;
    if (looks_like_prob && row_sum > 0.99 && row_sum < 1.01) {
      prob = best_value;
    } else {
      double sum = 0.0;
      for (int64_t c = 0; c < classes; ++c) {
        sum += std::exp(static_cast<double>(row[c] - best_value));
      }
      prob = 1.0 / sum;
    }
    if (best_index != 0 && best_index != previous) {
      text += alphabet[static_cast<size_t>(best_index)];
      confidence_sum += prob;
      ++kept;
    }
    previous = best_index;
  }
  result.text = text;
  result.confidence = kept > 0 ? confidence_sum / kept : 0.0;
  return result;
}

std::unique_ptr<OnnxRecognitionEngine> OnnxRecognitionEngine::create(
    const OnnxRecognitionConfig& config, std::string* error) {
  if (config.model_path.empty()) {
    if (error) *error = "model_path is empty";
    return nullptr;
  }
  std::string err;
  OnnxSessionConfig session_config;
  session_config.threads = config.intra_op_threads;
  session_config.provider = config.provider;
  session_config.allow_cpu_fallback = config.allow_cpu_fallback;
  session_config.warmup = config.warmup;
  session_config.log_severity_level = config.log_severity_level;
  session_config.profile_prefix = config.profile_prefix;
  if (config.warmup && config.warmup_width > 0) {
    session_config.warmup_shape = {1, 3, 48, config.warmup_width};
  }
  auto session = OnnxSession::create(config.model_path, session_config, &err);
  if (!session) {
    if (error) *error = err;
    return nullptr;
  }
  const auto inputs = session->inputs();
  const auto outputs = session->outputs();
  if (inputs.empty() || outputs.empty()) {
    if (error) *error = "model has no input/output tensors";
    return nullptr;
  }
  auto characters = session->metadata("character");
  if (characters.empty()) {
    if (error) *error = "model metadata has no 'character' table";
    return nullptr;
  }
  auto alphabet = build_ppocr_alphabet(characters);
  if (!outputs[0].shape.empty() && outputs[0].shape.back() > 0 &&
      static_cast<int64_t>(alphabet.size()) != outputs[0].shape.back()) {
    if (error) {
      *error = "alphabet size " + std::to_string(alphabet.size()) + " does not match model classes " +
               std::to_string(outputs[0].shape.back());
    }
    return nullptr;
  }
  std::unique_ptr<OnnxRecognitionEngine> engine(new OnnxRecognitionEngine());
  engine->active_provider_ = session->active_provider();
  engine->provider_fallback_reason_ = session->provider_fallback_reason();
  engine->session_ = std::move(session);
  engine->alphabet_ = std::move(alphabet);
  engine->input_name_ = inputs[0].name;
  engine->output_name_ = outputs[0].name;
  engine->model_id_ = config.model_id;
  return engine;
}

std::string OnnxRecognitionEngine::backend() const {
  return std::string("onnxruntime:") + to_string(active_provider_);
}

ExecutionProvider OnnxRecognitionEngine::active_provider() const { return active_provider_; }

const std::string& OnnxRecognitionEngine::provider_fallback_reason() const {
  return provider_fallback_reason_;
}

namespace {

// Build normalized NCHW [1,3,48,W] input: resize preserving aspect to height 48,
// place left in a canvas of width max(320, resized_width), zero-pad the rest.
bool build_rec_input(const image::Image& crop, std::vector<float>* nchw, int64_t* width) {
  if (crop.empty()) return false;
  const int target_h = 48;
  const double ratio = static_cast<double>(crop.width) / static_cast<double>(crop.height);
  const int resized_w = std::max(1, static_cast<int>(std::ceil(target_h * ratio)));
  const int canvas_w = std::min(4096, std::max(320, resized_w));
  const int draw_w = std::min(resized_w, canvas_w);
  image::Image rgb = crop;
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
  const image::Image resized = image::resize(rgb, draw_w, target_h);
  nchw->assign(static_cast<size_t>(3) * target_h * canvas_w, 0.0f);
  for (int c = 0; c < 3; ++c) {
    for (int y = 0; y < target_h; ++y) {
      for (int x = 0; x < draw_w; ++x) {
        const uint8_t v = resized.pixel(x, y)[c];
        // PaddleOCR normalization: (v / 255 - 0.5) / 0.5 = v / 127.5 - 1.
        (*nchw)[static_cast<size_t>(c) * target_h * canvas_w +
                static_cast<size_t>(y) * canvas_w + x] = static_cast<float>(v) / 127.5f - 1.0f;
      }
    }
  }
  *width = canvas_w;
  return true;
}

// Builds a padded NCHW batch tensor from several crops (all resized to height 48 and
// zero padded on the right to the widest canvas in the batch).
bool build_rec_batch(const std::vector<RecognitionRequest>& requests, std::vector<float>* nchw,
                     int64_t* batch, int64_t* width) {
  const int target_h = 48;
  std::vector<image::Image> resized;
  std::vector<int> widths;
  resized.reserve(requests.size());
  widths.reserve(requests.size());
  int canvas_w = 0;
  for (const auto& request : requests) {
    if (request.crop.empty()) return false;
    image::Image rgb = request.crop;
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
    const double ratio = static_cast<double>(rgb.width) / static_cast<double>(rgb.height);
    const int resized_w = std::max(1, static_cast<int>(std::ceil(target_h * ratio)));
    resized.push_back(image::resize(rgb, resized_w, target_h));
    widths.push_back(resized_w);
    canvas_w = std::max(canvas_w, std::min(4096, std::max(320, resized_w)));
  }
  const size_t n = requests.size();
  nchw->assign(n * 3 * target_h * static_cast<size_t>(canvas_w), 0.0f);
  for (size_t b = 0; b < n; ++b) {
    const int draw_w = std::min(widths[b], canvas_w);
    for (int c = 0; c < 3; ++c) {
      for (int y = 0; y < target_h; ++y) {
        for (int x = 0; x < draw_w; ++x) {
          const uint8_t v = resized[b].pixel(x, y)[c];
          (*nchw)[b * 3 * target_h * canvas_w + static_cast<size_t>(c) * target_h * canvas_w +
                  static_cast<size_t>(y) * canvas_w + x] = static_cast<float>(v) / 127.5f - 1.0f;
        }
      }
    }
  }
  *batch = static_cast<int64_t>(n);
  *width = canvas_w;
  return true;
}

}  // namespace

std::vector<RecognitionResponse> OnnxRecognitionEngine::recognize_batch(
    const std::vector<RecognitionRequest>& requests) const {
  std::vector<RecognitionResponse> responses;
  if (requests.empty()) return responses;
  if (!available()) {
    responses.assign(requests.size(), RecognitionResponse{});
    for (auto& response : responses) {
      response.model_id = model_id_;
      response.backend = backend();
      response.error = "onnx recognition engine is not available";
    }
    return responses;
  }
  OnnxTensor input;
  int64_t batch = 0;
  int64_t width = 0;
  if (!build_rec_batch(requests, &input.data, &batch, &width)) {
    // Fall back to the single-crop path so one bad crop cannot fail the whole batch.
    for (const auto& request : requests) responses.push_back(recognize(request));
    return responses;
  }
  input.shape = {batch, 3, 48, width};
  OnnxTensor output;
  std::string error;
  if (!session_->run(input_name_, input, output_name_, &output, &error) ||
      output.shape.size() != 3 || output.shape[0] != batch) {
    for (const auto& request : requests) responses.push_back(recognize(request));
    return responses;
  }
  const int64_t time_steps = output.shape[1];
  const int64_t classes = output.shape[2];
  responses.reserve(requests.size());
  for (int64_t b = 0; b < batch; ++b) {
    RecognitionResponse response;
    response.model_id = model_id_;
    response.backend = backend();
    const float* slice = output.data.data() + b * time_steps * classes;
    const CtcDecodeResult decoded = decode_ctc_greedy(slice, time_steps, classes, alphabet_);
    RecognitionCandidate candidate;
    candidate.text = decoded.text;
    candidate.confidence = decoded.confidence;
    candidate.kind = TextKind::Other;
    candidate.model_id = model_id_;
    response.candidates.push_back(std::move(candidate));
    responses.push_back(std::move(response));
  }
  return responses;
}

RecognitionResponse OnnxRecognitionEngine::recognize(const RecognitionRequest& request) const {
  RecognitionResponse response;
  response.model_id = model_id_;
  response.backend = backend();
  if (!available()) {
    response.error = "onnx recognition engine is not available";
    return response;
  }
  OnnxTensor input;
  int64_t width = 0;
  if (!build_rec_input(request.crop, &input.data, &width)) {
    response.error = "empty recognition crop";
    return response;
  }
  input.shape = {1, 3, 48, width};
  OnnxTensor output;
  std::string error;
  if (!session_->run(input_name_, input, output_name_, &output, &error)) {
    response.error = error;
    return response;
  }
  if (output.shape.size() != 3 || output.shape[1] <= 0 || output.shape[2] <= 0) {
    response.error = "unexpected recognition output shape";
    return response;
  }
  const CtcDecodeResult decoded = decode_ctc_greedy(
      output.data.data(), output.shape[1], output.shape[2], alphabet_);
  RecognitionCandidate candidate;
  candidate.text = decoded.text;
  candidate.confidence = decoded.confidence;
  candidate.kind = TextKind::Other;
  candidate.model_id = model_id_;
  response.candidates.push_back(std::move(candidate));
  return response;
}

}  // namespace ocrpro::recognition
