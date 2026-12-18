#pragma once

#include <map>
#include <string>
#include <vector>

#include "interfaces/recognition.hpp"

namespace ocrpro::recognition {

struct ReplayEntry {
  std::string text;
  double confidence = 0.0;
  TextKind kind = TextKind::Other;
};

/// Deterministic fixture backend for pipeline / exporter tests. It does NOT inspect
/// the image and must never be presented as an OCR model: every result it returns is
/// pre-recorded test data. Real recognition engines implement IRecognitionEngine.
class ReplayBackend : public IRecognitionEngine {
 public:
  explicit ReplayBackend(std::map<int, std::vector<ReplayEntry>> pages,
                         std::string model_id = "replay-fixture");

  static ReplayBackend from_json(const std::string& json_text);

  std::string id() const override { return model_id_; }
  std::string backend() const override { return "replay"; }
  bool available() const override { return true; }
  RecognitionResponse recognize(const RecognitionRequest& request) const override;

 private:
  std::map<int, std::vector<ReplayEntry>> pages_;
  std::string model_id_;
};

}  // namespace ocrpro::recognition
