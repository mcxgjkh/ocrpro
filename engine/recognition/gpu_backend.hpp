#pragma once

#include <string>
#include <vector>

struct OrtApi;
struct OrtSessionOptions;

namespace ocrpro::recognition {

/// Inference execution providers that OCR Pro may request. The shared core never
/// assumes a provider is present: every request is probed against the loaded
/// ONNX Runtime build and falls back to CPU when the provider is unavailable.
enum class ExecutionProvider {
  Cpu = 0,
  Cuda,
  TensorRT,
  OpenVINO,
  DirectML,
  WinML,
  Xnnpack,
  Nnapi,
};

const char* to_string(ExecutionProvider provider);
/// Parses "cpu" | "cuda" | "tensorrt" | "openvino" | "dml" | "winml" | "xnnpack" | "nnapi".
/// Unknown names fall back to Cpu and set `*recognized` to false when provided.
ExecutionProvider execution_provider_from_string(const std::string& name, bool* recognized = nullptr);

struct BackendProbeResult {
  ExecutionProvider provider = ExecutionProvider::Cpu;
  /// True when the provider could be appended to a fresh session options object.
  bool available = false;
  /// Runtime message (e.g. "provider not built into this onnxruntime").
  std::string detail;
};

/// Backend manager (plan chapter 6.2). It detects what the loaded ONNX Runtime
/// build actually supports, appends the requested provider, and reports the
/// provider that is really in use so the UI never claims GPU when CPU ran.
class GpuBackendManager {
 public:
  /// Requires OnnxRuntimeLibrary::shared().ensure_loaded() to have succeeded.
  /// CPU is always reported available once the runtime is loaded.
  static std::vector<BackendProbeResult> probe_all();

  /// Appends `provider` to `options`. Returns false and fills `error` when the
  /// provider cannot be used; the caller decides whether to fall back to CPU.
  static bool append(const OrtApi* api, OrtSessionOptions* options, ExecutionProvider provider,
                     std::string* error);

  /// Human-readable description of the active provider for UI/status output.
  static std::string describe(ExecutionProvider provider);
};

}  // namespace ocrpro::recognition
