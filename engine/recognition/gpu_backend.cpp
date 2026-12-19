#include "recognition/gpu_backend.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

#include <onnxruntime_c_api.h>

#include "recognition/onnx_runtime.hpp"

#if defined(_WIN32)
#include <windows.h>
#if __has_include(<winver.h>)
#include <winver.h>
#endif
#endif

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

#if defined(_WIN32)
/// Reads the version of the DirectML.dll currently loaded in this process. ORT 1.18's
/// DirectML EP fails at execution time (not at session creation) on the Windows inbox
/// DirectML 1.8, producing silent empty results, so the version is checked up front.
std::string loaded_directml_version() {
  HMODULE module = GetModuleHandleA("DirectML.dll");
  if (!module) {
    // Not loaded yet: load it now so the gate inspects the DLL that will actually be
    // used (an app-local DirectML.dll next to the exe wins over the Windows inbox one).
    module = LoadLibraryA("DirectML.dll");
  }
  if (!module) return {};
  char path[MAX_PATH] = {0};
  if (!GetModuleFileNameA(module, path, MAX_PATH)) return {};
#if defined(_WIN32) && __has_include(<winver.h>)
  DWORD handle = 0;
  const DWORD size = GetFileVersionInfoSizeA(path, &handle);
  if (!size) return {};
  std::vector<char> buffer(size);
  if (!GetFileVersionInfoA(path, 0, size, buffer.data())) return {};
  VS_FIXEDFILEINFO* info = nullptr;
  UINT length = 0;
  if (!VerQueryValueA(buffer.data(), "\\", reinterpret_cast<void**>(&info), &length) || !info) {
    return {};
  }
  return std::to_string(HIWORD(info->dwFileVersionMS)) + "." +
         std::to_string(LOWORD(info->dwFileVersionMS));
#else
  return {};
#endif
}
#endif

/// DirectML ships its provider factory as an exported symbol instead of an OrtApi
/// entry, so it is resolved dynamically from the loaded runtime library.
bool append_directml(const OrtApi* api, OrtSessionOptions* options, std::string* error) {
#if defined(_WIN32)
  const std::string version = loaded_directml_version();
  if (!version.empty()) {
    int major = 0, minor = 0;
    std::sscanf(version.c_str(), "%d.%d", &major, &minor);
    // Verified: DirectML 1.15.4 works; inbox 1.8.0 fails at Run with Gelu/Resize errors.
    const bool too_old = major < 1 || (major == 1 && minor < 13);
    if (too_old) {
      if (error) {
        *error = "DirectML.dll " + version +
                 " is too old for this ONNX Runtime build (need >= 1.13, verified 1.15.4); "
                 "place a newer DirectML.dll next to the executable";
      }
      return false;
    }
  }
#endif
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
    case ExecutionProvider::WinML: return "winml";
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
  if (key == "winml") return ExecutionProvider::WinML;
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
    case ExecutionProvider::WinML: return "Windows ML (WinML)";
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
    case ExecutionProvider::WinML:
      // WinML is delivered as a separate Windows runtime; ONNX Runtime builds that do
      // not register a WinML provider reject the generic append with a clear message,
      // which is reported as unavailable instead of silently falling back.
      return append_generic(api, options, "WinML", error);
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
      ExecutionProvider::OpenVINO, ExecutionProvider::DirectML, ExecutionProvider::WinML,
      ExecutionProvider::Xnnpack, ExecutionProvider::Nnapi,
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
