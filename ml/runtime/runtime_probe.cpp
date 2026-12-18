#include "runtime/runtime_probe.hpp"

#if defined(_WIN32)
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace ocrpro::ml {

RuntimeProbeResult probe_runtime_library(const std::vector<std::string>& candidate_names) {
  RuntimeProbeResult result;
  for (const auto& name : candidate_names) {
#if defined(_WIN32)
    HMODULE handle = LoadLibraryA(name.c_str());
    if (handle) {
      result.available = true;
      result.library_path = name;
      FreeLibrary(handle);
      return result;
    }
    result.error = "cannot load " + name + " (error " + std::to_string(GetLastError()) + ")";
#else
    void* handle = dlopen(name.c_str(), RTLD_LAZY | RTLD_LOCAL);
    if (handle) {
      result.available = true;
      result.library_path = name;
      dlclose(handle);
      return result;
    }
    const char* err = dlerror();
    result.error = err ? err : ("cannot load " + name);
#endif
  }
  return result;
}

}  // namespace ocrpro::ml
