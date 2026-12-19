#include "recognition/gpu_backend.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>

#include <onnxruntime_c_api.h>

#include "recognition/onnx_runtime.hpp"

namespace ocrpro::recognition {

namespace {

std::string lower(std::string text) {
  std::transform(text.begin(), text.end(), text.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return text;
}

std::string status_text(const OrtApi* api, OrtStatus* status) {
  if (!status) return {};
  const char* message = api->GetErrorMessage(status);
  std::string text = message ? message : "unknown onnxruntime error";
  api->ReleaseStatus(status);
  return text;
}

/// DirectML ships its provider factory as an exported symbol instead of an OrtApi
/// entry, so it is resolved dynamically from the loaded runtime library.
bool append_directml(const OrtApi* api, OrtSessionOptions* options, std::string* error) {
  auto& lib = OnnxRuntimeLibrary::shared();
  using DmlFactoryFn = OrtStatus* (ORT_API_CALL*)(OrtSessionOptions*, int);
  void* sym = lib.symbol("OrtSessionOptionsAppendExecutionProvider_DML");
  if (!sym) {
    if (error) *error = "DirectML provider factory symbol not exported by this runtime";
    return false;
  }
  auto fn = reinterpret_cast<DmlFactoryFn>(sym);
  OrtStatus* st = fn(options, 0);
  if (st) {
    if (error) *error = status_text(api, st);
    return false;
  }
  return true;
}

bool append_generic(const OrtApi* api, OrtSessionOptions* options, const char* provider_name,
                    std::string* error) {
  OrtStatus* st = api->SessionOptionsAppendExecutionProvider(options, provider_name, nullptr, nullptr, 0);
  if (st) {
    if (error) *error = status_text(api, st);
    return false;
  }
  return true;
}

}  // namespace

const char* to_string(ExecutionProvider provider) {
  switch (provider) {
    case ExecutionProvider::Cpu: return "cpu";
    case ExecutionProvider::Cuda: return "cuda";
    case ExecutionProvider::TensorRT: return "tensorrt";
    case ExecutionProvider::OpenVINO: return "openvino";
    case ExecutionProvider::DirectML: return "dml";
    case ExecutionProvider::Xnnpack: return "xnnpack";
    case ExecutionProvider::Nnapi: return "nnapi";
  }
  return "cpu";
}

ExecutionProvider execution_provider_from_string(const std::string& name, bool* recognized) {
  const std::string key = lower(name);
  if (recognized) *recognized = true;
  if (key == "cpu" || key.empty()) return ExecutionProvider::Cpu;
  if (key == "cuda" || key == "gpu") return ExecutionProvider::Cuda;
  if (key == "tensorrt" || key == "trt") return ExecutionProvider::TensorRT;
  if (key == "openvino" || key == "vino") return ExecutionProvider::OpenVINO;
  if (key == "dml" || key == "directml") return ExecutionProvider::DirectML;
  if (key == "xnnpack") return ExecutionProvider::Xnnpack;
  if (key == "nnapi") return ExecutionProvider::Nnapi;
  if (recognized) *recognized = false;
  return ExecutionProvider::Cpu;
}

std::string GpuBackendManager::describe(ExecutionProvider provider) {
  switch (provider) {
    case ExecutionProvider::Cpu: return "ONNX Runtime CPU";
    case ExecutionProvider::Cuda: return "ONNX Runtime CUDA (NVIDIA GPU)";
    case ExecutionProvider::TensorRT: return "ONNX Runtime TensorRT (NVIDIA GPU)";
    case ExecutionProvider::OpenVINO: return "ONNX Runtime OpenVINO (Intel)";
    case ExecutionProvider::DirectML: return "ONNX Runtime DirectML (Windows GPU)";
    case ExecutionProvider::Xnnpack: return "ONNX Runtime XNNPACK (CPU optimized)";
    case ExecutionProvider::Nnapi: return "ONNX Runtime NNAPI (Android NPU/GPU)";
  }
  return "ONNX Runtime CPU";
}

bool GpuBackendManager::append(const OrtApi* api, OrtSessionOptions* options,
                               ExecutionProvider provider, std::string* error) {
  if (!api || !options) {
    if (error) *error = "null api or session options";
    return false;
  }
  if (provider == ExecutionProvider::Cpu) return true;  // CPU is the implicit default

  switch (provider) {
    case ExecutionProvider::Cuda: {
      OrtCUDAProviderOptions cuda_options{};
      cuda_options.device_id = 0;
      OrtStatus* st = api->SessionOptionsAppendExecutionProvider_CUDA(options, &cuda_options);
      if (st) {
        if (error) *error = status_text(api, st);
        return false;
      }
      return true;
    }
    case ExecutionProvider::TensorRT: {
      OrtTensorRTProviderOptions trt_options{};
      trt_options.device_id = 0;
      trt_options.trt_fp16_enable = 0;  // precision changes must be evaluated explicitly
      OrtStatus* st = api->SessionOptionsAppendExecutionProvider_TensorRT(options, &trt_options);
      if (st) {
        if (error) *error = status_text(api, st);
        return false;
      }
      return true;
    }
    case ExecutionProvider::OpenVINO: {
      OrtOpenVINOProviderOptions ov_options{};
      ov_options.device_type = "GPU_FP32";
      OrtStatus* st = api->SessionOptionsAppendExecutionProvider_OpenVINO(options, &ov_options);
      if (st) {
        if (error) *error = status_text(api, st);
        return false;
      }
      return true;
    }
    case ExecutionProvider::DirectML:
      return append_directml(api, options, error);
    case ExecutionProvider::Xnnpack:
      // The generic append API expects the provider's registered upper-case name.
      return append_generic(api, options, "XNNPACK", error);
    case ExecutionProvider::Nnapi:
      // NNAPI has no C API entry in the vendored header; the generic append path
      // reports "unknown provider" on runtimes without it, which is reported as
      // unavailable instead of silently running on CPU.
      return append_generic(api, options, "NNAPI", error);
    case ExecutionProvider::Cpu:
      return true;
  }
  if (error) *error = "unsupported provider";
  return false;
}

std::vector<BackendProbeResult> GpuBackendManager::probe_all() {
  std::vector<BackendProbeResult> results;
  auto& lib = OnnxRuntimeLibrary::shared();
  if (!lib.ensure_loaded()) {
    BackendProbeResult unavailable;
    unavailable.provider = ExecutionProvider::Cpu;
    unavailable.available = false;
    unavailable.detail = lib.error();
    results.push_back(unavailable);
    return results;
  }
  const OrtApi* api = lib.api();
  const ExecutionProvider providers[] = {
      ExecutionProvider::Cpu,     ExecutionProvider::Cuda,   ExecutionProvider::TensorRT,
      ExecutionProvider::OpenVINO, ExecutionProvider::DirectML, ExecutionProvider::Xnnpack,
      ExecutionProvider::Nnapi,
  };
  for (ExecutionProvider provider : providers) {
    BackendProbeResult probe;
    probe.provider = provider;
    if (provider == ExecutionProvider::Cpu) {
      probe.available = true;
      probe.detail = "always available";
      results.push_back(probe);
      continue;
    }
    OrtSessionOptions* options = nullptr;
    if (OrtStatus* st = api->CreateSessionOptions(&options)) {
      probe.detail = status_text(api, st);
      results.push_back(probe);
      continue;
    }
    std::string error;
    probe.available = append(api, options, provider, &error);
    probe.detail = probe.available ? "provider available" : error;
    api->ReleaseSessionOptions(options);
    results.push_back(probe);
  }
  return results;
}

}  // namespace ocrpro::recognition
