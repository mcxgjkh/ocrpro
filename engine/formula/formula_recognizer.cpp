#include "formula/formula_recognizer.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <regex>
#include <stdexcept>

#include <nlohmann/json.hpp>

namespace ocrpro::formula {

namespace {

using json = nlohmann::json;
using recognition::OnnxSession;
using recognition::OnnxSessionConfig;
using recognition::OnnxTensor;

struct GrayImage {
  int w = 0;
  int h = 0;
  std::vector<uint8_t> pixels;
};

/// Mirrors rapid_latex_ocr's `PreProcess.pad` input conversion (`Image.convert("LA")`):
/// use luma when the alpha channel is absent/constant, otherwise the inverted alpha.
GrayImage to_gray_image(const image::Image& img) {
  GrayImage g;
  g.w = img.width;
  g.h = img.height;
  g.pixels.resize(static_cast<size_t>(g.w) * static_cast<size_t>(g.h));
  const size_t n = static_cast<size_t>(g.w) * static_cast<size_t>(g.h);
  bool alpha_variation = false;
  if (img.channels == 4) {
    const uint8_t a0 = img.data[3];
    for (size_t i = 0; i < n; ++i) {
      if (img.data[i * 4 + 3] != a0) {
        alpha_variation = true;
        break;
      }
    }
  }
  for (size_t i = 0; i < n; ++i) {
    if (img.channels == 4 && alpha_variation) {
      g.pixels[i] = static_cast<uint8_t>(255 - img.data[i * 4 + 3]);
    } else if (img.channels == 1) {
      g.pixels[i] = img.data[i];
    } else if (img.channels == 3) {
      const int r = img.data[i * 3];
      const int gg = img.data[i * 3 + 1];
      const int b = img.data[i * 3 + 2];
      g.pixels[i] = static_cast<uint8_t>((r * 299 + gg * 587 + b * 114 + 500) / 1000);
    } else {
      const int r = img.data[i * 4];
      const int gg = img.data[i * 4 + 1];
      const int b = img.data[i * 4 + 2];
      g.pixels[i] = static_cast<uint8_t>((r * 299 + gg * 587 + b * 114 + 500) / 1000);
    }
  }
  return g;
}

enum class ResampleKernel { Bilinear, Lanczos };

double kernel_value(ResampleKernel kernel, double x) {
  if (kernel == ResampleKernel::Bilinear) {
    const double ax = x < 0 ? -x : x;
    return ax < 1.0 ? 1.0 - ax : 0.0;
  }
  // Lanczos-3 (own pi constant: M_PI is not defined by MSVC without _USE_MATH_DEFINES)
  constexpr double kPi = 3.14159265358979323846;
  if (x < -3.0 || x >= 3.0) return 0.0;
  auto sinc = [](double v) {
    if (v == 0.0) return 1.0;
    const double p = v * kPi;
    return std::sin(p) / p;
  };
  return sinc(x) * sinc(x / 3.0);
}

/// Portable port of Pillow's 8bpc separable resample (ImagingResampleInner +
/// precompute_coeffs + _ImagingResample*_8bpc) for single-channel images, so the
/// formula preprocessing matches rapid_latex_ocr (which uses PIL) pixel for pixel.
struct PilCoeffs {
  int ksize = 0;
  int out_size = 0;
  std::vector<int> bounds;      // out_size * 2: xmin, xmax
  std::vector<int32_t> coeffs;  // out_size * ksize, fixed point
};

PilCoeffs precompute_pil_coeffs(int in_size, int out_size, ResampleKernel kernel) {
  constexpr int kPrecisionBits = 32 - 8 - 2;  // 22, as in Pillow
  const double support_base = kernel == ResampleKernel::Bilinear ? 1.0 : 3.0;
  double scale = static_cast<double>(in_size) / static_cast<double>(out_size);
  double filterscale = scale;
  if (filterscale < 1.0) filterscale = 1.0;
  const double support = support_base * filterscale;
  PilCoeffs result;
  result.out_size = out_size;
  result.ksize = static_cast<int>(std::ceil(support)) * 2 + 1;
  result.bounds.assign(static_cast<size_t>(out_size) * 2, 0);
  result.coeffs.assign(static_cast<size_t>(out_size) * result.ksize, 0);
  const double inv_filterscale = 1.0 / filterscale;
  std::vector<double> k(static_cast<size_t>(result.ksize), 0.0);
  for (int xx = 0; xx < out_size; ++xx) {
    const double center = (xx + 0.5) * scale;
    int xmin = static_cast<int>(center - support + 0.5);
    if (xmin < 0) xmin = 0;
    int xmax = static_cast<int>(center + support + 0.5);
    if (xmax > in_size) xmax = in_size;
    xmax -= xmin;
    double ww = 0.0;
    for (int x = 0; x < xmax; ++x) {
      const double w = kernel_value(kernel, (x + xmin - center + 0.5) * inv_filterscale);
      k[static_cast<size_t>(x)] = w;
      ww += w;
    }
    if (ww != 0.0) {
      for (int x = 0; x < xmax; ++x) k[static_cast<size_t>(x)] /= ww;
    }
    for (int x = xmax; x < result.ksize; ++x) k[static_cast<size_t>(x)] = 0.0;
    int32_t* kk = &result.coeffs[static_cast<size_t>(xx) * result.ksize];
    for (int x = 0; x < result.ksize; ++x) {
      const double v = k[static_cast<size_t>(x)] * static_cast<double>(1 << kPrecisionBits);
      kk[x] = static_cast<int32_t>(v < 0 ? -0.5 + v : 0.5 + v);
    }
    result.bounds[static_cast<size_t>(xx) * 2] = xmin;
    result.bounds[static_cast<size_t>(xx) * 2 + 1] = xmax;
  }
  return result;
}

uint8_t clip8_pil(int32_t value) {
  const int32_t idx = value >> (32 - 8 - 2);
  if (idx < 0) return 0;
  if (idx > 255) return 255;
  return static_cast<uint8_t>(idx);
}

GrayImage pil_resize_gray(const GrayImage& src, int new_w, int new_h, ResampleKernel kernel) {
  if (src.w == new_w && src.h == new_h) return src;
  constexpr int kPrecisionBits = 32 - 8 - 2;
  const int32_t rounding = 1 << (kPrecisionBits - 1);
  const PilCoeffs horiz = precompute_pil_coeffs(src.w, new_w, kernel);
  const PilCoeffs vert = precompute_pil_coeffs(src.h, new_h, kernel);
  // Horizontal pass: src (w x h) -> temp (new_w x h)
  std::vector<uint8_t> temp(static_cast<size_t>(new_w) * static_cast<size_t>(src.h), 0);
  for (int y = 0; y < src.h; ++y) {
    const uint8_t* line_in = src.pixels.data() + static_cast<size_t>(y) * src.w;
    uint8_t* line_out = temp.data() + static_cast<size_t>(y) * new_w;
    for (int xx = 0; xx < new_w; ++xx) {
      const int xmin = horiz.bounds[static_cast<size_t>(xx) * 2];
      const int count = horiz.bounds[static_cast<size_t>(xx) * 2 + 1];
      const int32_t* k = &horiz.coeffs[static_cast<size_t>(xx) * horiz.ksize];
      int32_t sum = rounding;
      for (int x = 0; x < count; ++x) sum += line_in[xmin + x] * k[x];
      line_out[xx] = clip8_pil(sum);
    }
  }
  // Vertical pass: temp (new_w x h) -> out (new_w x new_h)
  GrayImage out;
  out.w = new_w;
  out.h = new_h;
  out.pixels.assign(static_cast<size_t>(new_w) * static_cast<size_t>(new_h), 0);
  for (int yy = 0; yy < new_h; ++yy) {
    const int ymin = vert.bounds[static_cast<size_t>(yy) * 2];
    const int count = vert.bounds[static_cast<size_t>(yy) * 2 + 1];
    const int32_t* k = &vert.coeffs[static_cast<size_t>(yy) * vert.ksize];
    uint8_t* line_out = out.pixels.data() + static_cast<size_t>(yy) * new_w;
    for (int xx = 0; xx < new_w; ++xx) {
      int32_t sum = rounding;
      for (int y = 0; y < count; ++y) {
        sum += temp[static_cast<size_t>(ymin + y) * new_w + xx] * k[y];
      }
      line_out[xx] = clip8_pil(sum);
    }
  }
  return out;
}

GrayImage resize_gray(const GrayImage& src, int new_w, int new_h, ResampleKernel kernel) {
  return pil_resize_gray(src, new_w, new_h, kernel);
}

/// rapid_latex_ocr PreProcess.pad: grayscale normalize -> binarize/invert -> crop to
/// ink bounding box -> pad to a multiple of 32 with white. Returns false for a
/// blank/uniform image (nothing to recognize).
bool normalize_and_crop(const GrayImage& src, GrayImage* out) {
  const size_t total = static_cast<size_t>(src.w) * static_cast<size_t>(src.h);
  if (total == 0 || src.w <= 0 || src.h <= 0) return false;
  uint8_t mn = 255;
  uint8_t mx = 0;
  for (uint8_t v : src.pixels) {
    mn = std::min(mn, v);
    mx = std::max(mx, v);
  }
  if (mn == mx) return false;
  std::vector<double> norm(total);
  double sum = 0.0;
  const double range = static_cast<double>(mx - mn);
  for (size_t i = 0; i < total; ++i) {
    norm[i] = (static_cast<double>(src.pixels[i]) - mn) * 255.0 / range;
    sum += norm[i];
  }
  const double mean = sum / static_cast<double>(total);
  std::vector<uint8_t> gray(total, 0);
  std::vector<uint8_t> data(total, 0);
  if (mean > 128.0) {
    for (size_t i = 0; i < total; ++i) {
      gray[i] = norm[i] < 128.0 ? 255 : 0;
      data[i] = static_cast<uint8_t>(std::clamp(norm[i], 0.0, 255.0));
    }
  } else {
    for (size_t i = 0; i < total; ++i) {
      gray[i] = norm[i] > 128.0 ? 255 : 0;
      data[i] = static_cast<uint8_t>(std::clamp(255.0 - norm[i], 0.0, 255.0));
    }
  }
  int min_x = src.w, max_x = -1, min_y = src.h, max_y = -1;
  for (int y = 0; y < src.h; ++y) {
    for (int x = 0; x < src.w; ++x) {
      if (gray[static_cast<size_t>(y) * src.w + x] == 0) continue;
      min_x = std::min(min_x, x);
      max_x = std::max(max_x, x);
      min_y = std::min(min_y, y);
      max_y = std::max(max_y, y);
    }
  }
  if (max_x < 0) return false;
  const int cw = max_x - min_x + 1;
  const int ch = max_y - min_y + 1;
  const int pw = ((cw + 31) / 32) * 32;
  const int ph = ((ch + 31) / 32) * 32;
  GrayImage padded;
  padded.w = pw;
  padded.h = ph;
  padded.pixels.assign(static_cast<size_t>(pw) * static_cast<size_t>(ph), 255);
  for (int y = 0; y < ch; ++y) {
    for (int x = 0; x < cw; ++x) {
      padded.pixels[static_cast<size_t>(y) * pw + x] =
          data[static_cast<size_t>(min_y + y) * src.w + (min_x + x)];
    }
  }
  *out = std::move(padded);
  return true;
}

/// rapid_latex_ocr PreProcess.minmax_size: scale down to fit max dims, then pad
/// (white, anchored top-left) to at least min dims.
GrayImage minmax_size(const GrayImage& src, int max_w, int max_h, int min_w, int min_h) {
  GrayImage cur = src;
  const double ratio_w = static_cast<double>(cur.w) / static_cast<double>(max_w);
  const double ratio_h = static_cast<double>(cur.h) / static_cast<double>(max_h);
  const double ratio = std::max(ratio_w, ratio_h);
  if (ratio > 1.0) {
    const int nw = std::max(1, static_cast<int>(static_cast<double>(cur.w) / ratio));
    const int nh = std::max(1, static_cast<int>(static_cast<double>(cur.h) / ratio));
    cur = resize_gray(cur, nw, nh, ResampleKernel::Bilinear);
  }
  const int pw = std::max(cur.w, min_w);
  const int ph = std::max(cur.h, min_h);
  if (pw != cur.w || ph != cur.h) {
    GrayImage padded;
    padded.w = pw;
    padded.h = ph;
    padded.pixels.assign(static_cast<size_t>(pw) * static_cast<size_t>(ph), 255);
    for (int y = 0; y < cur.h; ++y) {
      for (int x = 0; x < cur.w; ++x) {
        padded.pixels[static_cast<size_t>(y) * pw + x] =
            cur.pixels[static_cast<size_t>(y) * cur.w + x];
      }
    }
    cur = std::move(padded);
  }
  return cur;
}

/// NCHW float tensor with the model's fixed mean/std normalization.
OnnxTensor to_normalized_tensor(const GrayImage& img) {
  constexpr float kMean = 0.7931f * 255.0f;
  constexpr float kInvStd = 1.0f / (0.1738f * 255.0f);
  OnnxTensor tensor;
  tensor.shape = {1, 1, img.h, img.w};
  tensor.data.resize(static_cast<size_t>(img.w) * static_cast<size_t>(img.h));
  for (size_t i = 0; i < tensor.data.size(); ++i) {
    tensor.data[i] = (static_cast<float>(img.pixels[i]) - kMean) * kInvStd;
  }
  return tensor;
}

std::string replace_all(std::string text, const std::string& from, const std::string& to) {
  if (from.empty()) return text;
  size_t pos = 0;
  while ((pos = text.find(from, pos)) != std::string::npos) {
    text.replace(pos, from.size(), to);
    pos += to.size();
  }
  return text;
}

std::string trim(const std::string& text) {
  size_t begin = 0;
  while (begin < text.size() && std::isspace(static_cast<unsigned char>(text[begin]))) ++begin;
  size_t end = text.size();
  while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) --end;
  return text.substr(begin, end - begin);
}

/// rapid_latex_ocr.LaTeXOCR.post_process (whitespace cleanup inside detected
/// \operatorname/\mathrm/\text/\mathbf groups and around non-letters).
std::string post_process_latex(const std::string& input) {
  using std::regex;
  using std::regex_replace;
  static const regex group_re(R"((\\(operatorname|mathrm|text|mathbf)\s?\*? \{.*?\}))");
  std::string working = input;
  {
    std::string result;
    auto begin = std::sregex_iterator(working.begin(), working.end(), group_re);
    auto end = std::sregex_iterator();
    size_t last = 0;
    for (auto it = begin; it != end; ++it) {
      const std::smatch& match = *it;
      result.append(working, last, static_cast<size_t>(match.position() - last));
      result.append(replace_all(match.str(0), " ", ""));
      last = static_cast<size_t>(match.position() + match.length());
    }
    result.append(working, last, working.size() - last);
    working = std::move(result);
  }
  static const regex noletter_noletter(R"((?!\\ )([^a-zA-Z])\s+?([^a-zA-Z]))");
  static const regex noletter_letter(R"((?!\\ )([^a-zA-Z])\s+?([a-zA-Z]))");
  static const regex letter_noletter(R"(([a-zA-Z])\s+?([^a-zA-Z]))");
  for (int iteration = 0; iteration < 64; ++iteration) {
    std::string next = regex_replace(working, noletter_noletter, "$1$2");
    next = regex_replace(next, noletter_letter, "$1$2");
    next = regex_replace(next, letter_noletter, "$1$2");
    if (next == working) break;
    working = std::move(next);
  }
  return working;
}

std::vector<std::string> load_tokenizer(const std::string& path, std::string* error) {
  std::vector<std::string> id_to_token;
  try {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
      if (error) *error = "cannot open tokenizer file: " + path;
      return {};
    }
    json root;
    in >> root;
    const json& vocab = root.at("model").at("vocab");
    int max_id = -1;
    for (auto it = vocab.begin(); it != vocab.end(); ++it) {
      max_id = std::max(max_id, it.value().get<int>());
    }
    id_to_token.assign(static_cast<size_t>(max_id + 1), "");
    for (auto it = vocab.begin(); it != vocab.end(); ++it) {
      const int id = it.value().get<int>();
      if (id >= 0) id_to_token[static_cast<size_t>(id)] = it.key();
    }
    if (root.contains("added_tokens") && root["added_tokens"].is_array()) {
      for (const auto& added : root["added_tokens"]) {
        const int id = added.value("id", -1);
        const std::string content = added.value("content", "");
        if (id >= 0 && !content.empty()) {
          if (static_cast<size_t>(id) >= id_to_token.size()) {
            id_to_token.resize(static_cast<size_t>(id) + 1);
          }
          id_to_token[static_cast<size_t>(id)] = content;
        }
      }
    }
  } catch (const std::exception& e) {
    if (error) *error = std::string("invalid tokenizer json: ") + e.what();
    return {};
  }
  if (id_to_token.empty() && error) *error = "tokenizer vocab is empty";
  return id_to_token;
}

std::shared_ptr<OnnxSession> open_session(const std::string& path,
                                          const FormulaRecognizerConfig& config,
                                          std::string* error) {
  OnnxSessionConfig session_config;
  session_config.threads = config.threads;
  session_config.disable_cpu_mem_arena = true;
  session_config.disable_mem_pattern = true;
  session_config.provider = config.provider;
  session_config.allow_cpu_fallback = config.allow_cpu_fallback;
  session_config.warmup = false;  // dynamic shapes; caller runs a real image
  std::unique_ptr<OnnxSession> session = OnnxSession::create(path, session_config, error);
  return std::shared_ptr<OnnxSession>(session.release());
}

}  // namespace

std::unique_ptr<OnnxFormulaRecognizer> OnnxFormulaRecognizer::create(
    const FormulaRecognizerConfig& config, std::string* error) {
  if (config.image_resizer_path.empty() || config.encoder_path.empty() ||
      config.decoder_path.empty() || config.tokenizer_path.empty()) {
    if (error) {
      *error = "formula recognizer requires image_resizer, encoder, decoder and tokenizer paths";
    }
    return nullptr;
  }
  auto recognizer = std::unique_ptr<OnnxFormulaRecognizer>(new OnnxFormulaRecognizer());
  recognizer->config_ = config;
  std::string open_error;
  recognizer->id_to_token_ = load_tokenizer(config.tokenizer_path, &open_error);
  if (recognizer->id_to_token_.empty()) {
    if (error) *error = open_error;
    return nullptr;
  }
  recognizer->resizer_ = open_session(config.image_resizer_path, config, &open_error);
  if (!recognizer->resizer_) {
    if (error) *error = "image resizer: " + open_error;
    return nullptr;
  }
  recognizer->encoder_ = open_session(config.encoder_path, config, &open_error);
  if (!recognizer->encoder_) {
    if (error) *error = "encoder: " + open_error;
    return nullptr;
  }
  recognizer->decoder_ = open_session(config.decoder_path, config, &open_error);
  if (!recognizer->decoder_) {
    if (error) *error = "decoder: " + open_error;
    return nullptr;
  }
  recognizer->active_provider_ = recognizer->encoder_->active_provider();
  recognizer->provider_fallback_reason_ = recognizer->encoder_->provider_fallback_reason();
  recognizer->available_ = true;
  return recognizer;
}

FormulaResult OnnxFormulaRecognizer::recognize(const image::Image& crop) const {
  FormulaResult result;
  if (!available_ || !resizer_ || !encoder_ || !decoder_) {
    result.error = "formula recognizer is not available";
    return result;
  }
  if (crop.empty()) {
    result.error = "empty formula crop";
    return result;
  }

  GrayImage gray = to_gray_image(crop);
  GrayImage padded;
  if (!normalize_and_crop(gray, &padded)) {
    result.error = "blank formula image";
    return result;
  }
  const GrayImage input_image = minmax_size(padded, config_.max_width, config_.max_height,
                                            config_.min_width, config_.min_height);

  const std::string resizer_in = resizer_->input_name(0);
  const std::string resizer_out = resizer_->output_name(0);
  const std::string encoder_in = encoder_->input_name(0);
  const std::string encoder_out = encoder_->output_name(0);
  const auto decoder_inputs = decoder_->inputs();
  if (decoder_inputs.size() != 3) {
    result.error = "decoder must expose 3 inputs (tokens, mask, context)";
    return result;
  }
  const std::string decoder_out = decoder_->output_name(0);

  // Adaptive width loop (rapid_latex_ocr loop_image_resizer): resize -> pad ->
  // image_resizer -> predicted width bucket; repeat until the width converges.
  double r = 1.0;
  int w = input_image.w;
  int h = input_image.h;
  GrayImage final_img = input_image;
  std::string error;
  for (int iteration = 0; iteration < 10; ++iteration) {
    const int current_h = static_cast<int>(h * r);
    GrayImage resized = resize_gray(input_image, w, current_h,
                                    r > 1.0 ? ResampleKernel::Bilinear : ResampleKernel::Lanczos);
    GrayImage resized_mm = minmax_size(resized, config_.max_width, config_.max_height,
                                       config_.min_width, config_.min_height);
    GrayImage processed;
    if (!normalize_and_crop(resized_mm, &processed)) {
      result.error = "formula preprocessing failed";
      return result;
    }
    OnnxTensor resizer_result;
    error.clear();
    if (!resizer_->run(resizer_in, to_normalized_tensor(processed), resizer_out, &resizer_result,
                       &error)) {
      result.error = error.empty() ? "image resizer run failed" : error;
      return result;
    }
    if (resizer_result.data.empty()) {
      result.error = "image resizer returned no data";
      return result;
    }
    const int64_t bins = resizer_result.shape.empty() ? 1 : resizer_result.shape.back();
    const size_t count = static_cast<size_t>(std::max<int64_t>(1, bins));
    if (count > resizer_result.data.size()) {
      result.error = "unexpected image resizer output size";
      return result;
    }
    const size_t start = resizer_result.data.size() - count;
    int best = 0;
    float best_value = resizer_result.data[start];
    for (size_t i = 1; i < count; ++i) {
      if (resizer_result.data[start + i] > best_value) {
        best_value = resizer_result.data[start + i];
        best = static_cast<int>(i);
      }
    }
    const int next_w = (best + 1) * 32;
    const int processed_w = processed.w;
    final_img = std::move(processed);
    if (next_w == processed_w) break;
    r = static_cast<double>(next_w) / static_cast<double>(processed_w);
    h = current_h;
    w = next_w;
  }

  OnnxTensor context;
  error.clear();
  if (!encoder_->run(encoder_in, to_normalized_tensor(final_img), encoder_out, &context, &error)) {
    result.error = error.empty() ? "formula encoder run failed" : error;
    return result;
  }
  if (context.shape.size() != 3 || context.data.empty()) {
    result.error = "unexpected formula encoder output shape";
    return result;
  }

  // Greedy autoregressive decoding (temperature ~0 -> argmax; deterministic).
  std::vector<int64_t> ids{config_.bos_token};
  std::vector<uint8_t> mask{1};
  std::vector<int64_t> produced;
  const int max_seq = std::max(1, config_.max_seq_len);
  double prob_sum = 0.0;
  int prob_count = 0;
  for (int step = 0; step < max_seq; ++step) {
    const size_t keep = static_cast<size_t>(max_seq);
    const size_t start = ids.size() > keep ? ids.size() - keep : 0;
    std::vector<int64_t> x(ids.begin() + static_cast<std::ptrdiff_t>(start), ids.end());
    std::vector<uint8_t> m(mask.begin() + static_cast<std::ptrdiff_t>(start), mask.end());
    const int64_t x_len = static_cast<int64_t>(x.size());
    const int64_t m_len = static_cast<int64_t>(m.size());
    std::vector<recognition::OnnxTypedInput> inputs;
    inputs.reserve(3);
    inputs.push_back(recognition::make_int64_input(decoder_inputs[0].name, {1, x_len}, std::move(x)));
    inputs.push_back(recognition::make_bool_input(decoder_inputs[1].name, {1, m_len}, std::move(m)));
    inputs.push_back(recognition::make_float_input(decoder_inputs[2].name, context.shape,
                                                   context.data));
    OnnxTensor logits;
    error.clear();
    if (!decoder_->run_typed(inputs, decoder_out, &logits, &error)) {
      result.error = error.empty() ? "formula decoder run failed" : error;
      return result;
    }
    if (logits.shape.size() != 3 || logits.data.empty()) {
      result.error = "unexpected formula decoder output shape";
      return result;
    }
    const int64_t steps = logits.shape[1];
    const int64_t vocab = logits.shape[2];
    if (steps <= 0 || vocab <= 0 ||
        static_cast<size_t>(steps * vocab) > logits.data.size()) {
      result.error = "unexpected formula decoder output size";
      return result;
    }
    const size_t offset = static_cast<size_t>((steps - 1) * vocab);
    int64_t best_id = 0;
    float best_val = logits.data[offset];
    float max_val = best_val;
    for (int64_t i = 1; i < vocab; ++i) {
      const float v = logits.data[offset + static_cast<size_t>(i)];
      if (v > best_val) {
        best_val = v;
        best_id = i;
      }
      if (v > max_val) max_val = v;
    }
    double denom = 0.0;
    for (int64_t i = 0; i < vocab; ++i) {
      denom += std::exp(static_cast<double>(logits.data[offset + static_cast<size_t>(i)]) -
                        static_cast<double>(max_val));
    }
    const double top1 =
        denom > 0.0 ? std::exp(static_cast<double>(best_val) - static_cast<double>(max_val)) / denom : 0.0;

    ids.push_back(best_id);
    mask.push_back(1);
    if (best_id == config_.eos_token) break;
    if (best_id != config_.bos_token && best_id != config_.pad_token) {
      produced.push_back(best_id);
      prob_sum += top1;
      ++prob_count;
    }
  }

  std::string raw;
  for (int64_t id : produced) {
    if (id < 0 || static_cast<size_t>(id) >= id_to_token_.size()) continue;
    raw += id_to_token_[static_cast<size_t>(id)];
  }
  // ByteLevel escape for space; special tokens never contribute text.
  raw = replace_all(raw, "\xC4\xA0", " ");
  raw = replace_all(raw, "[EOS]", "");
  raw = replace_all(raw, "[BOS]", "");
  raw = replace_all(raw, "[PAD]", "");
  const std::string latex = post_process_latex(trim(raw));
  if (latex.empty()) {
    result.error = "empty formula output";
    return result;
  }
  result.latex = latex;
  result.confidence = prob_count > 0 ? prob_sum / static_cast<double>(prob_count) : 0.0;
  result.ok = true;
  return result;
}

FormulaApplyCounters apply_formula_recognizer(odm::Document& doc,
                                              const IFormulaRecognizer& recognizer,
                                              const FormulaCropFn& crop) {
  FormulaApplyCounters counters;
  for (auto& page : doc.pages) {
    for (auto& block : page.blocks) {
      if (block.type != odm::BlockType::Formula) continue;
      if (block.unrecognized || !block.formula_latex.empty()) continue;
      ++counters.candidates;
      image::Image region;
      try {
        if (crop) region = crop(page, block);
      } catch (...) {
        region = image::Image{};
      }
      if (region.empty()) {
        ++counters.no_image;
        continue;
      }
      FormulaResult out;
      try {
        out = recognizer.recognize(region);
      } catch (...) {
        out = FormulaResult{};
      }
      if (out.ok && !out.latex.empty()) {
        block.formula_latex = out.latex;
        ++counters.recognized;
      } else {
        // Keep image evidence; never fabricate a formula.
        block.unrecognized = true;
        ++counters.failed;
      }
    }
  }
  return counters;
}

std::string normalize_latex_whitespace(const std::string& latex) {
  return post_process_latex(latex);
}

}  // namespace ocrpro::formula
