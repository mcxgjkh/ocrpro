#include "recognition/onnx_runtime.hpp"

#include <cstdlib>
#include <cstring>
#include <stdexcept>

#if defined(_WIN32)
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#include <onnxruntime_c_api.h>

namespace ocrpro::recognition {

namespace {

void* open_library(const std::string& path, std::string* error) {
#if defined(_WIN32)
  HMODULE handle = LoadLibraryA(path.c_str());
  if (!handle && error) *error = "LoadLibrary failed: " + path;
  return reinterpret_cast<void*>(handle);
#else
  void* handle = dlopen(path.c_str(), RTLD_LAZY | RTLD_LOCAL);
  if (!handle && error) {
    const char* e = dlerror();
    *error = e ? e : ("dlopen failed: " + path);
  }
  return handle;
#endif
}

void* library_symbol(void* handle, const char* name) {
#if defined(_WIN32)
  return reinterpret_cast<void*>(GetProcAddress(reinterpret_cast<HMODULE>(handle), name));
#else
  return dlsym(handle, name);
#endif
}

std::string ort_error_text(const OrtApi* api, OrtStatus* status) {
  if (!status) return {};
  const char* message = api->GetErrorMessage(status);
  const std::string text = message ? message : "unknown onnxruntime error";
  api->ReleaseStatus(status);
  return text;
}

}  // namespace

OnnxRuntimeLibrary& OnnxRuntimeLibrary::shared() {
  static OnnxRuntimeLibrary instance;
  return instance;
}

bool OnnxRuntimeLibrary::ensure_loaded(const std::string& explicit_path) {
  if (api_) return true;
  if (!error_.empty()) return false;
  using GetApiBaseFn = const OrtApiBase* (*)();
  std::vector<std::string> candidates;
  if (!explicit_path.empty()) candidates.push_back(explicit_path);
  if (const char* env = std::getenv("OCRPRO_ONNXRUNTIME_LIB")) {
    if (*env) candidates.push_back(env);
  }
#if defined(_WIN32)
  candidates.push_back("onnxruntime.dll");
#elif defined(__APPLE__)
  candidates.push_back("libonnxruntime.dylib");
#else
  candidates.push_back("libonnxruntime.so");
  candidates.push_back("libonnxruntime.so.1");
#endif
  std::string last_error;
  for (const auto& candidate : candidates) {
    std::string err;
    void* handle = open_library(candidate, &err);
    if (!handle) {
      last_error = err;
      continue;
    }
    auto get_base = reinterpret_cast<GetApiBaseFn>(library_symbol(handle, "OrtGetApiBase"));
    if (!get_base) {
      last_error = "OrtGetApiBase symbol not found in " + candidate;
      continue;
    }
    const OrtApiBase* base = get_base();
    if (!base) {
      last_error = "OrtGetApiBase returned null";
      continue;
    }
    const OrtApi* api = base->GetApi(ORT_API_VERSION);
    if (!api) {
      base->GetVersionString();
      last_error = "runtime does not support ORT_API_VERSION 18";
      continue;
    }
    OrtEnv* env = nullptr;
    OrtStatus* status = api->CreateEnv(ORT_LOGGING_LEVEL_WARNING, "ocrpro", &env);
    if (status) {
      last_error = ort_error_text(api, status);
      continue;
    }
    handle_ = handle;
    api_ = api;
    env_ = env;
    const char* version = base->GetVersionString();
    version_ = version ? version : "";
    error_.clear();
    return true;
  }
  error_ = last_error.empty() ? "onnxruntime library not found" : last_error;
  return false;
}

std::string OnnxRuntimeLibrary::version_string() const { return version_; }

namespace {

std::vector<OnnxIoInfo> describe_io(const OrtApi* api, OrtSession* session, bool input) {
  std::vector<OnnxIoInfo> result;
  OrtAllocator* allocator = nullptr;
  if (api->GetAllocatorWithDefaultOptions(&allocator) != nullptr) return result;
  size_t count = 0;
  OrtStatus* st = input ? api->SessionGetInputCount(session, &count)
                        : api->SessionGetOutputCount(session, &count);
  if (st) {
    api->ReleaseStatus(st);
    return result;
  }
  for (size_t i = 0; i < count; ++i) {
    OnnxIoInfo info;
    char* name = nullptr;
    st = input ? api->SessionGetInputName(session, i, allocator, &name)
               : api->SessionGetOutputName(session, i, allocator, &name);
    if (st) {
      api->ReleaseStatus(st);
      continue;
    }
    info.name = name ? name : "";
    allocator->Free(allocator, name);
    OrtTypeInfo* type_info = nullptr;
    st = input ? api->SessionGetInputTypeInfo(session, i, &type_info)
               : api->SessionGetOutputTypeInfo(session, i, &type_info);
    if (st) {
      api->ReleaseStatus(st);
      result.push_back(info);
      continue;
    }
    const OrtTensorTypeAndShapeInfo* tensor_info = nullptr;
    OrtStatus* cast_status = api->CastTypeInfoToTensorInfo(type_info, &tensor_info);
    if (cast_status) {
      api->ReleaseStatus(cast_status);
    } else if (tensor_info) {
      ONNXTensorElementDataType element_type = ONNX_TENSOR_ELEMENT_DATA_TYPE_UNDEFINED;
      if (api->GetTensorElementType(tensor_info, &element_type) == nullptr) {
        info.element_type = static_cast<int>(element_type);
      }
      size_t rank = 0;
      if (api->GetDimensionsCount(tensor_info, &rank) == nullptr) {
        info.shape.resize(rank);
        if (rank > 0) api->GetDimensions(tensor_info, info.shape.data(), rank);
      }
    }
    api->ReleaseTypeInfo(type_info);
    result.push_back(std::move(info));
  }
  return result;
}

}  // namespace

OnnxSession::~OnnxSession() {
  const OrtApi* api = OnnxRuntimeLibrary::shared().api();
  if (api) {
    if (memory_info_) api->ReleaseMemoryInfo(static_cast<OrtMemoryInfo*>(memory_info_));
    if (session_) api->ReleaseSession(static_cast<OrtSession*>(session_));
  }
}

std::unique_ptr<OnnxSession> OnnxSession::create(const std::string& model_path, int threads,
                                                 std::string* error) {
  return create(model_path, OnnxSessionConfig{threads, false, false}, error);
}

std::unique_ptr<OnnxSession> OnnxSession::create(const std::string& model_path,
                                                 const OnnxSessionConfig& config,
                                                 std::string* error) {
  auto& lib = OnnxRuntimeLibrary::shared();
  if (!lib.ensure_loaded()) {
    if (error) *error = lib.error();
    return nullptr;
  }
  const OrtApi* api = lib.api();
  OrtSessionOptions* options = nullptr;
  OrtStatus* st = api->CreateSessionOptions(&options);
  if (st) {
    if (error) *error = ort_error_text(api, st);
    return nullptr;
  }
  if (config.threads > 0) {
    if (OrtStatus* s = api->SetIntraOpNumThreads(options, config.threads)) api->ReleaseStatus(s);
  }
  if (OrtStatus* s = api->SetSessionGraphOptimizationLevel(options, ORT_ENABLE_ALL)) {
    api->ReleaseStatus(s);
  }
  if (config.disable_mem_pattern) {
    if (OrtStatus* s = api->DisableMemPattern(options)) api->ReleaseStatus(s);
  }
  if (config.disable_cpu_mem_arena) {
    if (OrtStatus* s = api->DisableCpuMemArena(options)) api->ReleaseStatus(s);
  }
  OrtSession* session = nullptr;
#if defined(_WIN32)
  // The C API maps CreateSession to CreateSessionW (wide chars) on Windows.
  const int wide_len = MultiByteToWideChar(CP_UTF8, 0, model_path.c_str(), -1, nullptr, 0);
  std::wstring wide_path(static_cast<size_t>(wide_len > 0 ? wide_len : 0), L'\0');
  if (wide_len > 0) {
    MultiByteToWideChar(CP_UTF8, 0, model_path.c_str(), -1, wide_path.data(), wide_len);
  }
  st = api->CreateSession(lib.env(), wide_path.c_str(), options, &session);
#else
  st = api->CreateSession(lib.env(), model_path.c_str(), options, &session);
#endif
  api->ReleaseSessionOptions(options);
  if (st) {
    if (error) *error = ort_error_text(api, st);
    return nullptr;
  }
  OrtMemoryInfo* mem_info = nullptr;
  st = api->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault, &mem_info);
  if (st) {
    if (error) *error = ort_error_text(api, st);
    api->ReleaseSession(session);
    return nullptr;
  }
  std::unique_ptr<OnnxSession> wrapper(new OnnxSession());
  wrapper->model_path_ = model_path;
  wrapper->session_ = session;
  wrapper->memory_info_ = mem_info;
  return wrapper;
}

std::vector<OnnxIoInfo> OnnxSession::inputs() const {
  return describe_io(OnnxRuntimeLibrary::shared().api(), static_cast<OrtSession*>(session_), true);
}

std::vector<OnnxIoInfo> OnnxSession::outputs() const {
  return describe_io(OnnxRuntimeLibrary::shared().api(), static_cast<OrtSession*>(session_), false);
}

std::string OnnxSession::input_name(size_t index) const {
  const auto list = inputs();
  return index < list.size() ? list[index].name : std::string();
}

std::string OnnxSession::output_name(size_t index) const {
  const auto list = outputs();
  return index < list.size() ? list[index].name : std::string();
}

std::string OnnxSession::metadata(const std::string& key) const {
  const OrtApi* api = OnnxRuntimeLibrary::shared().api();
  auto* session = static_cast<OrtSession*>(session_);
  OrtModelMetadata* meta = nullptr;
  if (OrtStatus* s = api->SessionGetModelMetadata(session, &meta)) {
    api->ReleaseStatus(s);
    return {};
  }
  OrtAllocator* allocator = nullptr;
  if (OrtStatus* s = api->GetAllocatorWithDefaultOptions(&allocator)) {
    api->ReleaseStatus(s);
    api->ReleaseModelMetadata(meta);
    return {};
  }
  char* value = nullptr;
  OrtStatus* st = api->ModelMetadataLookupCustomMetadataMap(meta, allocator, key.c_str(), &value);
  std::string out;
  if (!st && value) {
    out = value;
    allocator->Free(allocator, value);
  } else if (st) {
    api->ReleaseStatus(st);
  }
  api->ReleaseModelMetadata(meta);
  return out;
}

bool OnnxSession::run(const std::string& input_name, const OnnxTensor& input,
                      const std::string& output_name, OnnxTensor* output,
                      std::string* error) const {
  if (!output) {
    if (error) *error = "output tensor is null";
    return false;
  }
  const OrtApi* api = OnnxRuntimeLibrary::shared().api();
  auto* session = static_cast<OrtSession*>(session_);
  auto* mem_info = static_cast<OrtMemoryInfo*>(memory_info_);

  std::vector<float> input_copy = input.data;
  OrtValue* input_value = nullptr;
  const char* input_names[1] = {input_name.c_str()};
  const char* output_names[1] = {output_name.c_str()};
  OrtStatus* st = api->CreateTensorWithDataAsOrtValue(
      mem_info, input_copy.data(), input_copy.size() * sizeof(float), input.shape.data(),
      input.shape.size(), ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &input_value);
  if (st) {
    if (error) *error = ort_error_text(api, st);
    return false;
  }
  OrtValue* output_value = nullptr;
  st = api->Run(session, nullptr, input_names, &input_value, 1, output_names, 1, &output_value);
  api->ReleaseValue(input_value);
  if (st) {
    if (error) *error = ort_error_text(api, st);
    return false;
  }
  OrtTensorTypeAndShapeInfo* info = nullptr;
  st = api->GetTensorTypeAndShape(output_value, &info);
  if (st) {
    if (error) *error = ort_error_text(api, st);
    api->ReleaseValue(output_value);
    return false;
  }
  size_t rank = 0;
  api->GetDimensionsCount(info, &rank);
  output->shape.resize(rank);
  if (rank > 0) api->GetDimensions(info, output->shape.data(), rank);
  size_t count = 0;
  if (OrtStatus* s = api->GetTensorShapeElementCount(info, &count)) {
    api->ReleaseStatus(s);
    api->ReleaseTensorTypeAndShapeInfo(info);
    api->ReleaseValue(output_value);
    if (error) *error = "cannot read output element count";
    return false;
  }
  api->ReleaseTensorTypeAndShapeInfo(info);
  float* data = nullptr;
  st = api->GetTensorMutableData(output_value, reinterpret_cast<void**>(&data));
  if (st) {
    if (error) *error = ort_error_text(api, st);
    api->ReleaseValue(output_value);
    return false;
  }
  output->data.assign(data, data + count);
  api->ReleaseValue(output_value);
  return true;
}

}  // namespace ocrpro::recognition
