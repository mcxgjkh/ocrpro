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

void* OnnxRuntimeLibrary::symbol(const char* name) const {
  if (!handle_ || !name) return nullptr;
  return library_symbol(handle_, name);
}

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
    if (session_ && !profile_prefix_.empty()) {
      OrtAllocator* allocator = nullptr;
      if (api->GetAllocatorWithDefaultOptions(&allocator) == nullptr && allocator) {
        char* profile_path = nullptr;
        OrtStatus* st = api->SessionEndProfiling(static_cast<OrtSession*>(session_), allocator,
                                                 &profile_path);
        if (st) {
          api->ReleaseStatus(st);
        }
        if (profile_path) {
          OrtStatus* free_status = api->AllocatorFree(allocator, profile_path);
          if (free_status) api->ReleaseStatus(free_status);
        }
      }
    }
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

  auto build_options = [&](ExecutionProvider provider, OrtSessionOptions** out,
                          std::string* provider_error) -> bool {
    OrtSessionOptions* options = nullptr;
    OrtStatus* st = api->CreateSessionOptions(&options);
    if (st) {
      if (provider_error) *provider_error = ort_error_text(api, st);
      return false;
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
    if (config.log_severity_level >= 0) {
      if (OrtStatus* s = api->SetSessionLogSeverityLevel(options, config.log_severity_level)) {
        api->ReleaseStatus(s);
      }
    }
    if (!config.profile_prefix.empty()) {
#if defined(_WIN32)
      // ORTCHAR_T is wchar_t on Windows; convert the UTF-8 prefix like CreateSession.
      const int wide_len =
          MultiByteToWideChar(CP_UTF8, 0, config.profile_prefix.c_str(), -1, nullptr, 0);
      std::wstring wide_prefix(static_cast<size_t>(wide_len > 0 ? wide_len : 0), L'\0');
      if (wide_len > 0) {
        MultiByteToWideChar(CP_UTF8, 0, config.profile_prefix.c_str(), -1, wide_prefix.data(),
                            wide_len);
      }
      if (OrtStatus* s = api->EnableProfiling(options, wide_prefix.c_str())) {
        api->ReleaseStatus(s);
      }
#else
      if (OrtStatus* s = api->EnableProfiling(options, config.profile_prefix.c_str())) {
        api->ReleaseStatus(s);
      }
#endif
    }
    if (provider != ExecutionProvider::Cpu) {
      std::string append_error;
      if (!GpuBackendManager::append(api, options, provider, &append_error)) {
        api->ReleaseSessionOptions(options);
        if (provider_error) *provider_error = append_error;
        return false;
      }
    }
    *out = options;
    return true;
  };

  ExecutionProvider active = config.provider;
  std::string fallback_reason;
  OrtSessionOptions* options = nullptr;
  if (!build_options(active, &options, &fallback_reason)) {
    if (active == ExecutionProvider::Cpu || !config.allow_cpu_fallback) {
      if (error) {
        *error = active == ExecutionProvider::Cpu
                     ? fallback_reason
                     : ("provider " + std::string(to_string(active)) + " unavailable: " +
                        fallback_reason);
      }
      return nullptr;
    }
    // Requested provider is not usable in this runtime build: fall back explicitly.
    active = ExecutionProvider::Cpu;
    fallback_reason = "requested provider " + std::string(to_string(config.provider)) +
                      " unavailable: " + fallback_reason;
    if (!build_options(active, &options, &fallback_reason)) {
      if (error) *error = fallback_reason;
      return nullptr;
    }
  }
  auto create_session = [&](OrtSessionOptions* opts, OrtSession** out) -> std::string {
#if defined(_WIN32)
    // The C API maps CreateSession to CreateSessionW (wide chars) on Windows.
    const int wide_len = MultiByteToWideChar(CP_UTF8, 0, model_path.c_str(), -1, nullptr, 0);
    std::wstring wide_path(static_cast<size_t>(wide_len > 0 ? wide_len : 0), L'\0');
    if (wide_len > 0) {
      MultiByteToWideChar(CP_UTF8, 0, model_path.c_str(), -1, wide_path.data(), wide_len);
    }
    OrtStatus* status = api->CreateSession(lib.env(), wide_path.c_str(), opts, out);
#else
    OrtStatus* status = api->CreateSession(lib.env(), model_path.c_str(), opts, out);
#endif
    return status ? ort_error_text(api, status) : std::string();
  };

  OrtSession* session = nullptr;
  std::string session_error = create_session(options, &session);
  api->ReleaseSessionOptions(options);
  if (!session_error.empty() && active != ExecutionProvider::Cpu && config.allow_cpu_fallback) {
    // The provider was appended but the session could not be created (missing driver,
    // device or kernel): retry explicitly on CPU and report the real backend.
    fallback_reason = "session creation failed on provider " + std::string(to_string(active)) +
                      ": " + session_error;
    active = ExecutionProvider::Cpu;
    OrtSessionOptions* cpu_options = nullptr;
    std::string cpu_error;
    if (!build_options(active, &cpu_options, &cpu_error)) {
      if (error) *error = cpu_error;
      return nullptr;
    }
    session_error = create_session(cpu_options, &session);
    api->ReleaseSessionOptions(cpu_options);
  }
  if (!session_error.empty()) {
    if (error) *error = session_error;
    return nullptr;
  }
  OrtMemoryInfo* mem_info = nullptr;
  OrtStatus* mem_status = api->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault, &mem_info);
  if (mem_status) {
    if (error) *error = ort_error_text(api, mem_status);
    api->ReleaseSession(session);
    return nullptr;
  }
  std::unique_ptr<OnnxSession> wrapper(new OnnxSession());
  wrapper->model_path_ = model_path;
  wrapper->session_ = session;
  wrapper->memory_info_ = mem_info;
  wrapper->active_provider_ = active;
  wrapper->provider_fallback_reason_ = fallback_reason;
  wrapper->profile_prefix_ = config.profile_prefix;
  if (config.warmup) {
    // Best-effort warmup: a failure here must never break session creation.
    const auto in = wrapper->inputs();
    const auto out = wrapper->outputs();
    // Warmup only for single-input models: multi-input graphs (e.g. layout models with
    // image + im_shape + scale_factor) would be fed an incomplete input set.
    if (in.size() == 1 && !out.empty() && config.warmup_shape.size() == 4) {
      const std::vector<int64_t> shape = config.warmup_shape;
      OnnxTensor dummy;
      dummy.shape = shape;
      dummy.data.assign(static_cast<size_t>(shape[0] * shape[1] * shape[2] * shape[3]), 0.0f);
      OnnxTensor ignored;
      std::string warmup_error;
      wrapper->run(in[0].name, dummy, out[0].name, &ignored, &warmup_error);
    }
  }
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

std::vector<std::string> OnnxSession::multi_input_names() const {
  std::vector<std::string> names;
  for (const auto& info : inputs()) names.push_back(info.name);
  return names;
}

bool OnnxSession::run_multi(const std::vector<std::pair<std::string, OnnxTensor>>& inputs,
                            const std::string& output_name, OnnxTensor* output,
                            std::string* error) const {
  if (!output) {
    if (error) *error = "output tensor is null";
    return false;
  }
  if (inputs.empty()) {
    if (error) *error = "no inputs";
    return false;
  }
  const OrtApi* api = OnnxRuntimeLibrary::shared().api();
  auto* session = static_cast<OrtSession*>(session_);
  auto* mem_info = static_cast<OrtMemoryInfo*>(memory_info_);

  // Input buffers must outlive the Run call, so keep the copies alive here.
  std::vector<std::vector<float>> buffers;
  buffers.reserve(inputs.size());
  std::vector<OrtValue*> values(inputs.size(), nullptr);
  std::vector<const char*> names;
  names.reserve(inputs.size());
  for (size_t i = 0; i < inputs.size(); ++i) {
    buffers.push_back(inputs[i].second.data);
    names.push_back(inputs[i].first.c_str());
    OrtStatus* st = api->CreateTensorWithDataAsOrtValue(
        mem_info, buffers.back().data(), buffers.back().size() * sizeof(float),
        inputs[i].second.shape.data(), inputs[i].second.shape.size(),
        ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &values[i]);
    if (st) {
      if (error) *error = ort_error_text(api, st);
      for (size_t k = 0; k < i; ++k) api->ReleaseValue(values[k]);
      return false;
    }
  }
  const char* output_names[1] = {output_name.c_str()};
  OrtValue* output_value = nullptr;
  OrtStatus* st = api->Run(session, nullptr, names.data(), values.data(), values.size(),
                           output_names, 1, &output_value);
  for (OrtValue* value : values) api->ReleaseValue(value);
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

OnnxTypedInput make_float_input(const std::string& name, std::vector<int64_t> shape,
                                std::vector<float> values) {
  OnnxTypedInput input;
  input.name = name;
  input.type = OnnxElementType::Float32;
  input.shape = std::move(shape);
  input.floats = std::move(values);
  return input;
}

OnnxTypedInput make_int64_input(const std::string& name, std::vector<int64_t> shape,
                                std::vector<int64_t> values) {
  OnnxTypedInput input;
  input.name = name;
  input.type = OnnxElementType::Int64;
  input.shape = std::move(shape);
  input.int64s = std::move(values);
  return input;
}

OnnxTypedInput make_bool_input(const std::string& name, std::vector<int64_t> shape,
                               std::vector<uint8_t> values) {
  OnnxTypedInput input;
  input.name = name;
  input.type = OnnxElementType::Bool;
  input.shape = std::move(shape);
  input.bools = std::move(values);
  return input;
}

bool OnnxSession::run_typed(const std::vector<OnnxTypedInput>& inputs,
                            const std::string& output_name, OnnxTensor* output,
                            std::string* error) const {
  if (!output) {
    if (error) *error = "output tensor is null";
    return false;
  }
  if (inputs.empty()) {
    if (error) *error = "no inputs";
    return false;
  }
  const OrtApi* api = OnnxRuntimeLibrary::shared().api();
  auto* session = static_cast<OrtSession*>(session_);
  auto* mem_info = static_cast<OrtMemoryInfo*>(memory_info_);

  // Buffers must stay alive until Run returns; reserve so inner vector storage
  // never moves while we hand out pointers.
  std::vector<std::vector<float>> float_buffers;
  std::vector<std::vector<int64_t>> int_buffers;
  std::vector<std::vector<uint8_t>> bool_buffers;
  float_buffers.reserve(inputs.size());
  int_buffers.reserve(inputs.size());
  bool_buffers.reserve(inputs.size());

  std::vector<OrtValue*> values(inputs.size(), nullptr);
  std::vector<const char*> names;
  names.reserve(inputs.size());
  auto release_values = [&](size_t count) {
    for (size_t k = 0; k < count; ++k) {
      if (values[k]) api->ReleaseValue(values[k]);
    }
  };

  for (size_t i = 0; i < inputs.size(); ++i) {
    const OnnxTypedInput& in = inputs[i];
    size_t expected = 1;
    for (int64_t dim : in.shape) {
      if (dim <= 0) {
        if (error) *error = "typed input " + in.name + " has non-positive dimension";
        release_values(i);
        return false;
      }
      expected *= static_cast<size_t>(dim);
    }
    const void* data = nullptr;
    size_t bytes = 0;
    ONNXTensorElementDataType elem_type = ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT;
    switch (in.type) {
      case OnnxElementType::Float32:
        if (in.floats.size() != expected) {
          if (error) *error = "typed input " + in.name + " float data size mismatch";
          release_values(i);
          return false;
        }
        float_buffers.push_back(in.floats);
        data = float_buffers.back().data();
        bytes = expected * sizeof(float);
        elem_type = ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT;
        break;
      case OnnxElementType::Int64:
        if (in.int64s.size() != expected) {
          if (error) *error = "typed input " + in.name + " int64 data size mismatch";
          release_values(i);
          return false;
        }
        int_buffers.push_back(in.int64s);
        data = int_buffers.back().data();
        bytes = expected * sizeof(int64_t);
        elem_type = ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64;
        break;
      case OnnxElementType::Bool:
        if (in.bools.size() != expected) {
          if (error) *error = "typed input " + in.name + " bool data size mismatch";
          release_values(i);
          return false;
        }
        bool_buffers.push_back(in.bools);
        data = bool_buffers.back().data();
        bytes = expected * sizeof(uint8_t);
        elem_type = ONNX_TENSOR_ELEMENT_DATA_TYPE_BOOL;
        break;
    }
    names.push_back(in.name.c_str());
    OrtStatus* st = api->CreateTensorWithDataAsOrtValue(
        mem_info, const_cast<void*>(data), bytes, in.shape.data(), in.shape.size(), elem_type,
        &values[i]);
    if (st) {
      if (error) *error = ort_error_text(api, st);
      release_values(i);
      return false;
    }
  }

  const char* output_names[1] = {output_name.c_str()};
  OrtValue* output_value = nullptr;
  OrtStatus* st = api->Run(session, nullptr, names.data(), values.data(), values.size(),
                           output_names, 1, &output_value);
  release_values(values.size());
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
  float* out_data = nullptr;
  st = api->GetTensorMutableData(output_value, reinterpret_cast<void**>(&out_data));
  if (st) {
    if (error) *error = ort_error_text(api, st);
    api->ReleaseValue(output_value);
    return false;
  }
  output->data.assign(out_data, out_data + count);
  api->ReleaseValue(output_value);
  return true;
}

}  // namespace ocrpro::recognition
