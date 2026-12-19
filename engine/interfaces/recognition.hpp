#pragma once

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "core/types.hpp"
#include "image/image.hpp"

namespace ocrpro::recognition {

struct RecognitionRequest {
  image::Image crop;      // image region to recognize (may be empty for replay backends)
  Rect bbox;              // region in full-page coordinates
  int page_index = 0;
  int region_index = 0;   // sequential index within the page
  std::string language_hint;  // "zh" | "en" | "mixed" | "" (auto)
  bool allow_formula = true;
};

struct RecognitionCandidate {
  std::string text;
  double confidence = 0.0;  // raw confidence from this model
  TextKind kind = TextKind::Other;
  std::string model_id;
};

struct RecognitionResponse {
  std::vector<RecognitionCandidate> candidates;  // best first
  std::string model_id;
  std::string backend;
  std::string error;
  bool ok() const { return error.empty() && !candidates.empty(); }
  const RecognitionCandidate* best() const {
    return candidates.empty() ? nullptr : &candidates.front();
  }
};

/// Unified recognition interface (Chapter 3.3). Implementations wrap a concrete
/// inference runtime; the pipeline only talks to this interface.
class IRecognitionEngine {
 public:
  virtual ~IRecognitionEngine() = default;
  virtual std::string id() const = 0;
  virtual std::string backend() const = 0;
  virtual bool available() const = 0;
  virtual RecognitionResponse recognize(const RecognitionRequest& request) const = 0;

  /// True when the backend can run several regions in one session call (batching).
  /// The default implementation loops over `recognize`, so backends stay correct
  /// without implementing batching.
  virtual bool supports_batch() const { return false; }

  /// Recognizes several regions at once. Results align with `requests`.
  virtual std::vector<RecognitionResponse> recognize_batch(
      const std::vector<RecognitionRequest>& requests) const {
    std::vector<RecognitionResponse> out;
    out.reserve(requests.size());
    for (const auto& request : requests) out.push_back(recognize(request));
    return out;
  }
};

/// Factory-based backend registry so models can be added without touching the pipeline.
class BackendRegistry {
 public:
  using Factory = std::function<std::unique_ptr<IRecognitionEngine>()>;

  void register_backend(const std::string& name, Factory factory);
  std::unique_ptr<IRecognitionEngine> create(const std::string& name) const;
  std::vector<std::string> names() const;
  bool contains(const std::string& name) const;

 private:
  std::map<std::string, Factory> factories_;
};

}  // namespace ocrpro::recognition
