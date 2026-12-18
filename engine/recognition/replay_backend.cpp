#include "recognition/replay_backend.hpp"

#include <stdexcept>

#include <nlohmann/json.hpp>

namespace ocrpro::recognition {

using json = nlohmann::json;

ReplayBackend::ReplayBackend(std::map<int, std::vector<ReplayEntry>> pages, std::string model_id)
    : pages_(std::move(pages)), model_id_(std::move(model_id)) {}

ReplayBackend ReplayBackend::from_json(const std::string& json_text) {
  json root;
  try {
    root = json::parse(json_text);
  } catch (const std::exception& e) {
    throw std::runtime_error(std::string("replay fixture parse error: ") + e.what());
  }
  std::map<int, std::vector<ReplayEntry>> pages;
  std::string model_id = root.value("model_id", "replay-fixture");
  if (root.contains("pages") && root["pages"].is_object()) {
    for (auto it = root["pages"].begin(); it != root["pages"].end(); ++it) {
      const int page = std::stoi(it.key());
      std::vector<ReplayEntry> entries;
      for (const auto& ej : it.value()) {
        ReplayEntry e;
        e.text = ej.value("text", "");
        e.confidence = ej.value("confidence", 0.0);
        try {
          e.kind = text_kind_from_string(ej.value("kind", "other"));
        } catch (...) {
          e.kind = TextKind::Other;
        }
        entries.push_back(std::move(e));
      }
      pages[page] = std::move(entries);
    }
  }
  return ReplayBackend(std::move(pages), model_id);
}

RecognitionResponse ReplayBackend::recognize(const RecognitionRequest& request) const {
  RecognitionResponse resp;
  resp.model_id = model_id_;
  resp.backend = backend();
  const auto page_it = pages_.find(request.page_index);
  if (page_it == pages_.end() || request.region_index < 0 ||
      request.region_index >= static_cast<int>(page_it->second.size())) {
    resp.error = "replay fixture has no entry for page " + std::to_string(request.page_index) +
                 " region " + std::to_string(request.region_index);
    return resp;
  }
  const auto& e = page_it->second[static_cast<size_t>(request.region_index)];
  RecognitionCandidate c;
  c.text = e.text;
  c.confidence = e.confidence;
  c.kind = e.kind;
  c.model_id = model_id_;
  resp.candidates.push_back(std::move(c));
  return resp;
}

}  // namespace ocrpro::recognition
