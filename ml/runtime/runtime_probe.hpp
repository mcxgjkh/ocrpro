#pragma once

#include <string>
#include <vector>

namespace ocrpro::ml {

struct RuntimeProbeResult {
  bool available = false;
  std::string library_path;
  std::string error;
};

/// Try to load an inference runtime shared library by candidate names (for example
/// "onnxruntime", "libonnxruntime.so", "onnxruntime.dll", "paddle_inference").
/// Loading is only a capability probe; model sessions are created by backends.
RuntimeProbeResult probe_runtime_library(const std::vector<std::string>& candidate_names);

}  // namespace ocrpro::ml
