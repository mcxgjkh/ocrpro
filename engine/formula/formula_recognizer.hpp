#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "document/odm.hpp"
#include "image/image.hpp"
#include "recognition/gpu_backend.hpp"
#include "recognition/onnx_runtime.hpp"

namespace ocrpro::formula {

/// Configuration for the LaTeX formula recognizer (RapidLaTeXOCR ONNX models,
/// MIT license; model binaries are not committed and live under
/// OCRProData/Models/Formula/rapid-latex-ocr/<version>/).
struct FormulaRecognizerConfig {
  std::string image_resizer_path;
  std::string encoder_path;
  std::string decoder_path;
  std::string tokenizer_path;
  int max_width = 672;
  int max_height = 192;
  int min_width = 32;
  int min_height = 32;
  int max_seq_len = 512;
  int bos_token = 1;
  int eos_token = 2;
  int pad_token = 0;
  int threads = 0;
  /// Execution provider for the three formula sessions (CPU when unavailable).
  recognition::ExecutionProvider provider = recognition::ExecutionProvider::Cpu;
  bool allow_cpu_fallback = true;
};

/// Result of recognizing one cropped formula image. `ok == false` means the
/// formula was not recognized (runtime error, blank crop, empty output). Callers
/// must keep the original image evidence instead of inventing a formula.
struct FormulaResult {
  std::string latex;
  /// Mean top-1 softmax probability of the generated tokens (informational).
  double confidence = 0.0;
  bool ok = false;
  std::string error;
};

/// Independent formula recognition interface (plan task 7): it is intentionally
/// not a subclass of the text recognition interface because the lifecycle
/// (image -> encoder -> autoregressive decoder -> tokenizer) and failure semantics
/// differ from OCR line recognition.
class IFormulaRecognizer {
 public:
  virtual ~IFormulaRecognizer() = default;
  virtual std::string id() const = 0;
  virtual bool available() const = 0;
  virtual FormulaResult recognize(const image::Image& crop) const = 0;
};

/// C++ ONNX Runtime implementation: image_resizer (adaptive width) + encoder +
/// greedy autoregressive decoder + BPE tokenizer.json decoding + LaTeX cleanup.
class OnnxFormulaRecognizer : public IFormulaRecognizer {
 public:
  static std::unique_ptr<OnnxFormulaRecognizer> create(const FormulaRecognizerConfig& config,
                                                       std::string* error = nullptr);

  std::string id() const override { return "rapid-latex-ocr-onnx"; }
  bool available() const override { return available_; }
  FormulaResult recognize(const image::Image& crop) const override;

  /// Provider actually used by the encoder session (recorded for provenance).
  recognition::ExecutionProvider active_provider() const { return active_provider_; }
  /// Number of decoder steps in the last recognize call is not tracked here
  /// (const/thread-safe API); result.confidence reflects the decoded tokens.
  size_t vocab_size() const { return id_to_token_.size(); }

 private:
  OnnxFormulaRecognizer() = default;
  FormulaRecognizerConfig config_;
  std::shared_ptr<recognition::OnnxSession> resizer_;
  std::shared_ptr<recognition::OnnxSession> encoder_;
  std::shared_ptr<recognition::OnnxSession> decoder_;
  std::vector<std::string> id_to_token_;
  bool available_ = false;
  recognition::ExecutionProvider active_provider_ = recognition::ExecutionProvider::Cpu;
  std::string provider_fallback_reason_;
};

/// Crops the original-image region of a formula block. The caller resolves the
/// image path (e.g. relative to the ODM file or an image root).
using FormulaCropFn = std::function<image::Image(const odm::Page&, const odm::LayoutBlock&)>;

/// Applies a formula recognizer to ODM formula blocks that have no latex yet and
/// are not marked unrecognized. Successful results get `formula_latex`; failures
/// set `unrecognized = true` and never invent a formula. Returns counters.
struct FormulaApplyCounters {
  int candidates = 0;
  int recognized = 0;
  int failed = 0;
  int no_image = 0;
};
FormulaApplyCounters apply_formula_recognizer(odm::Document& doc,
                                              const formula::IFormulaRecognizer& recognizer,
                                              const FormulaCropFn& crop);

/// Whitespace cleanup applied to recognized LaTeX (port of rapid_latex_ocr's
/// LaTeXOCR.post_process). Exposed for tests and reuse by other formula tools.
std::string normalize_latex_whitespace(const std::string& latex);

}  // namespace ocrpro::formula
