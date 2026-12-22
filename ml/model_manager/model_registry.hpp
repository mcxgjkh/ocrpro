#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ocrpro::ml {

/// A file belonging to a model package.
struct ModelFile {
  std::string name;
  uint64_t size_bytes = 0;
  std::string sha256;
  /// Optional direct download URL for wheel-less model packages (empty for PyPI wheels).
  std::string url;
};

/// Everything the project must record about a model before it may be shipped.
/// Fields mirror Chapter 3.3 / 13.3 of the project plan.
struct ModelDescriptor {
  std::string id;
  std::string name;
  std::string version;
  std::string category;  // General | ChineseHandwriting | EnglishHandwriting | Multilingual | Formula | Layout | DeepReview
  std::vector<ModelFile> files;
  std::vector<std::string> languages;
  std::vector<std::string> scenarios;
  std::string runtime;   // onnxruntime | paddle_inference | ...
  std::vector<std::string> platforms;
  std::vector<std::string> hardware;
  std::string source_url;
  std::string license;
  bool license_checked = false;
  std::string license_notes;
  struct Accuracy {
    std::string dataset;
    double cer = -1.0;  // -1 = not evaluated
    double wer = -1.0;
    int samples = 0;
  } accuracy;
  struct Speed {
    std::string hardware;
    double ms_per_page = -1.0;
  } speed;
  int memory_mb = 0;
  int vram_mb = 0;
  /// candidate | evaluated | verified | blocked
  std::string status = "candidate";
  std::string notes;

  uint64_t total_size_bytes() const;
};

/// Checks that all mandatory provenance fields exist. Returns empty string if valid,
/// otherwise a human-readable reason.
std::string validate_descriptor(const ModelDescriptor& d);

/// Load / save the model registry JSON (docs/architecture/MODEL_REGISTRY.md is generated from it).
class ModelRegistry {
 public:
  static ModelRegistry from_json(const std::string& json_text);
  static ModelRegistry from_file(const std::string& path);
  std::string to_json(int indent = 2) const;

  void add(const ModelDescriptor& descriptor);
  const ModelDescriptor* find(const std::string& id) const;
  std::vector<ModelDescriptor> list() const;
  std::vector<ModelDescriptor> by_category(const std::string& category) const;
  /// A model is deployable only when its license was checked and it is not blocked.
  bool is_deployable(const std::string& id) const;

 private:
  std::vector<ModelDescriptor> models_;
};

}  // namespace ocrpro::ml
