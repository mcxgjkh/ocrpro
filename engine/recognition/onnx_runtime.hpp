#pragma once

#include <cstdint>
#include <memory>
#include <utility>
#include <string>
#include <vector>

#include "recognition/gpu_backend.hpp"

// Opaque ONNX Runtime C types (we only include the C API header in the .cpp file).
struct OrtApi;
struct OrtEnv;

namespace ocrpro::recognition {

struct OnnxIoInfo {
  std::string name;
  std::vector<int64_t> shape;  // -1 means dynamic
  int element_type = 0;
};

struct OnnxTensor {
  std::vector<int64_t> shape;
  std::vector<float> data;
};

/// Element types accepted by OnnxSession::run_typed (values match the ONNX enum).
enum class OnnxElementType : int {
  Float32 = 1,
  Int64 = 7,
  Bool = 9,
};

/// One typed input tensor for models that take int64/bool inputs besides floats
/// (e.g. the formula decoder: token ids + attention mask + float context).
struct OnnxTypedInput {
  std::string name;
  OnnxElementType type = OnnxElementType::Float32;
  std::vector<int64_t> shape;
  std::vector<float> floats;
  std::vector<int64_t> int64s;
  std::vector<uint8_t> bools;  // one byte per element (0 = false, non-zero = true)
};

OnnxTypedInput make_float_input(const std::string& name, std::vector<int64_t> shape,
                                std::vector<float> values);
OnnxTypedInput make_int64_input(const std::string& name, std::vector<int64_t> shape,
                                std::vector<int64_t> values);
OnnxTypedInput make_bool_input(const std::string& name, std::vector<int64_t> shape,
                               std::vector<uint8_t> values);

/// Process-wide dynamically loaded ONNX Runtime C API. No link-time dependency:
/// the runtime library is resolved at first use (env OCRPRO_ONNXRUNTIME_LIB or
/// standard library names), so builds and tests work without the runtime installed.
class OnnxRuntimeLibrary {
 public:
  static OnnxRuntimeLibrary& shared();

  bool ensure_loaded(const std::string& explicit_path = {});
  bool loaded() const { return api_ != nullptr; }
  const std::string& error() const { return error_; }
  std::string version_string() const;
  /// Opaque OrtApi pointer cast back in onnx_runtime.cpp.
  const OrtApi* api() const { return api_; }
  OrtEnv* env() const { return env_; }
  /// Raw library handle (dlopen/LoadLibrary) used for optional extension symbols
  /// such as the DirectML provider factory that is not part of the C API header.
  void* handle() const { return handle_; }
  /// Looks up an exported symbol in the loaded runtime library (nullptr if absent).
  void* symbol(const char* name) const;

 private:
  OnnxRuntimeLibrary() = default;
  void* handle_ = nullptr;
  const OrtApi* api_ = nullptr;
  OrtEnv* env_ = nullptr;
  std::string error_;
  std::string version_;
};

/// Thin RAII wrapper around one OrtSession supporting metadata lookup and a single
/// float-input/single-float-output Run (enough for PP-OCR rec/det/cls models).
/// Session creation tuning. `disable_cpu_mem_arena` / `disable_mem_pattern` trade a
/// little per-run allocation overhead for a much lower retained peak memory (useful for
/// large DBNet detection graphs on 1600px+ pages and on mobile/desktop clients).
struct OnnxSessionConfig {
  int threads = 0;
  bool disable_cpu_mem_arena = false;
  bool disable_mem_pattern = false;
  /// Requested execution provider; falls back to CPU when unavailable and
  /// `allow_cpu_fallback` is true (the provider actually used is reported by
  /// OnnxSession::active_provider()).
  ExecutionProvider provider = ExecutionProvider::Cpu;
  /// When false, session creation fails instead of silently running on CPU.
  bool allow_cpu_fallback = true;
  /// Run one dummy inference right after session creation so the first real page does
  /// not pay kernel/allocator warmup cost (plan 6.3). Only used together with
  /// `warmup_shape`; an empty shape disables warmup because a guessed shape can break
  /// models with minimum-size constraints.
  bool warmup = true;
  std::vector<int64_t> warmup_shape;
  /// >= 0 sets the ORT session log severity (0=verbose, 1=info, 2=warning, 3=error);
  /// -1 keeps the runtime default. Diagnostic aid (e.g. CPU fallback node notices).
  int log_severity_level = -1;
  /// Non-empty enables ORT profiling with this file prefix; the profiling JSON is
  /// written when the session is destroyed (CUDA/DirectML performance diagnosis).
  std::string profile_prefix;
};

class OnnxSession {
 public:
  ~OnnxSession();
  OnnxSession(const OnnxSession&) = delete;
  OnnxSession& operator=(const OnnxSession&) = delete;

  /// Returns nullptr and fills `error` when the runtime or model cannot be loaded.
  static std::unique_ptr<OnnxSession> create(const std::string& model_path, int threads = 0,
                                             std::string* error = nullptr);
  static std::unique_ptr<OnnxSession> create(const std::string& model_path,
                                             const OnnxSessionConfig& config,
                                             std::string* error = nullptr);

  std::vector<OnnxIoInfo> inputs() const;
  std::vector<OnnxIoInfo> outputs() const;
  /// Reads a custom metadata key (e.g. "character" embedded in PP-OCR rec models).
  std::string metadata(const std::string& key) const;

  bool run(const std::string& input_name, const OnnxTensor& input,
           const std::string& output_name, OnnxTensor* output, std::string* error = nullptr) const;

  /// Runs a model with several float inputs (e.g. image + im_shape + scale_factor).
  std::vector<std::string> multi_input_names() const;
  bool run_multi(const std::vector<std::pair<std::string, OnnxTensor>>& inputs,
                 const std::string& output_name, OnnxTensor* output,
                 std::string* error = nullptr) const;

  /// Run with typed inputs (float32/int64/bool) and a float32 output. Used by models
  /// such as the LaTeX formula decoder whose token/mask inputs are int64/bool.
  bool run_typed(const std::vector<OnnxTypedInput>& inputs, const std::string& output_name,
                 OnnxTensor* output, std::string* error = nullptr) const;

  std::string input_name(size_t index = 0) const;
  std::string output_name(size_t index = 0) const;

  /// Execution provider that actually runs this session (never a wish).
  ExecutionProvider active_provider() const { return active_provider_; }
  /// Non-empty when a requested provider was unavailable and CPU was used instead.
  const std::string& provider_fallback_reason() const { return provider_fallback_reason_; }

 private:
  OnnxSession() = default;
  std::string model_path_;
  void* session_ = nullptr;  // OrtSession*
  void* memory_info_ = nullptr;  // OrtMemoryInfo*
  ExecutionProvider active_provider_ = ExecutionProvider::Cpu;
  std::string provider_fallback_reason_;
  std::string profile_prefix_;
};

}  // namespace ocrpro::recognition
