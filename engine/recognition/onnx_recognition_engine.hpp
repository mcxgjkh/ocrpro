#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "interfaces/recognition.hpp"
#include "recognition/onnx_runtime.hpp"

namespace ocrpro::recognition {

struct OnnxRecognitionConfig {
  std::string model_path;       // PP-OCRv4 rec ONNX (metadata contains "character")
  int intra_op_threads = 0;     // 0 = runtime default
  /// Requested execution provider; CPU is used (and reported) when unavailable.
  ExecutionProvider provider = ExecutionProvider::Cpu;
  /// When false, creation fails instead of falling back to CPU.
  bool allow_cpu_fallback = true;
  /// Run one dummy inference after session creation (first-page latency).
  bool warmup = true;
  int warmup_width = 320;
  std::string model_id = "ppocrv4-onnx-rec";
  /// ORT diagnostics (see OnnxSessionConfig): -1 = default log level; >=0 sets it.
  int log_severity_level = -1;
  /// Non-empty enables ORT profiling with this file prefix (written when sessions end).
  std::string profile_prefix;
};

struct CtcDecodeResult {
  std::string text;
  double confidence = 0.0;
};

/// Build the full CTC alphabet: index 0 = blank, then model metadata lines
/// (6623 characters), then space at the end (matching PP-OCRv4 training).
std::vector<std::string> build_ppocr_alphabet(const std::string& metadata_character_block);

/// Greedy CTC decode over logits shaped [T, C] (row-major, probabilities or logits;
/// softmax is applied per timestep). `alphabet` must have C entries.
CtcDecodeResult decode_ctc_greedy(const float* data, int64_t time_steps, int64_t classes,
                                  const std::vector<std::string>& alphabet);

/// Native PP-OCRv4 recognition backend loaded through the dynamic ONNX Runtime C API.
/// Implements IRecognitionEngine so the shared pipeline can use it on any platform.
class OnnxRecognitionEngine : public IRecognitionEngine {
 public:
  static std::unique_ptr<OnnxRecognitionEngine> create(const OnnxRecognitionConfig& config,
                                                       std::string* error = nullptr);

  std::string id() const override { return model_id_; }
  /// Backend string recorded in ODM nodes, e.g. "onnxruntime:cpu" / "onnxruntime:cuda".
  std::string backend() const override;
  ExecutionProvider active_provider() const;
  const std::string& provider_fallback_reason() const;
  bool available() const override { return session_ != nullptr && !input_name_.empty(); }
  RecognitionResponse recognize(const RecognitionRequest& request) const override;

  bool supports_batch() const override { return true; }
  /// Runs up to `max_batch` crops in a single session call (crops are padded to the
  /// widest crop in the batch; the padded area decodes to CTC blanks).
  std::vector<RecognitionResponse> recognize_batch(
      const std::vector<RecognitionRequest>& requests) const override;

 private:
  OnnxRecognitionEngine() = default;
  std::shared_ptr<OnnxSession> session_;
  std::vector<std::string> alphabet_;
  std::string input_name_;
  std::string output_name_;
  std::string model_id_;
  ExecutionProvider active_provider_ = ExecutionProvider::Cpu;
  std::string provider_fallback_reason_;
};

}  // namespace ocrpro::recognition
