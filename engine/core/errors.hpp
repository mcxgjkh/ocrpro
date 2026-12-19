#pragma once

#include <algorithm>
#include <cctype>
#include <string>

namespace ocrpro::core {

/// True when a runtime error string looks like an out-of-memory condition from the
/// ONNX Runtime / execution provider (CUDA, DirectML) or a C++ allocation failure.
/// Used to drive graceful degradation (smaller detection input, per-region retry)
/// instead of treating OOM as "no text found".
inline bool is_out_of_memory_error(const std::string& error) {
  if (error.empty()) return false;
  std::string lower = error;
  std::transform(lower.begin(), lower.end(), lower.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  static const char* const kNeedles[] = {
      "out of memory",
      "outofmemory",
      "not enough memory",
      "bad_alloc",
      "failed to allocate",
      "allocation failed",
      "memory allocation",
      "cudaerrormemoryallocation",
      "e_outofmemory",
  };
  for (const char* needle : kNeedles) {
    if (lower.find(needle) != std::string::npos) return true;
  }
  return false;
}

}  // namespace ocrpro::core
