#include "model_manager/model_registry.hpp"

#include <fstream>
#include <sstream>
#include <stdexcept>

#include <nlohmann/json.hpp>

namespace ocrpro::ml {

using json = nlohmann::json;

uint64_t ModelDescriptor::total_size_bytes() const {
  uint64_t total = 0;
  for (const auto& f : files) total += f.size_bytes;
  return total;
}

std::string validate_descriptor(const ModelDescriptor& d) {
  if (d.id.empty()) return "missing model id";
  if (d.name.empty()) return "missing model name";
  if (d.version.empty()) return "missing model version";
  if (d.runtime.empty()) return "missing inference runtime";
  if (d.source_url.empty()) return "missing model source";
  if (d.license.empty()) return "missing license";
  if (d.platforms.empty()) return "missing supported platforms";
  for (const auto& f : d.files) {
    if (f.name.empty()) return "model file without name";
    if (f.sha256.size() != 64) return "invalid sha256 for " + f.name;
    if (!f.url.empty() && f.url.rfind("http://", 0) != 0 && f.url.rfind("https://", 0) != 0) {
      return "invalid download url for " + f.name;
    }
  }
  if (!d.license_checked) return "license has not been checked";
  if (d.status == "blocked") return "model is blocked";
  return {};
}

ModelRegistry ModelRegistry::from_json(const std::string& json_text) {
  json root;
  try {
    root = json::parse(json_text);
  } catch (const std::exception& e) {
    throw std::runtime_error(std::string("model registry JSON error: ") + e.what());
  }
  ModelRegistry reg;
  const auto& arr = root.contains("models") ? root["models"] : root;
  if (!arr.is_array()) throw std::runtime_error("model registry must contain a models array");
  for (const auto& mj : arr) {
    ModelDescriptor d;
    d.id = mj.value("id", "");
    d.name = mj.value("name", "");
    d.version = mj.value("version", "");
    d.category = mj.value("category", "");
    if (mj.contains("files") && mj["files"].is_array()) {
      for (const auto& fj : mj["files"]) {
        ModelFile f;
        f.name = fj.value("name", "");
        f.size_bytes = fj.value("size_bytes", static_cast<uint64_t>(0));
        f.sha256 = fj.value("sha256", "");
        f.url = fj.value("url", "");
        d.files.push_back(std::move(f));
      }
    }
    if (mj.contains("languages")) d.languages = mj["languages"].get<std::vector<std::string>>();
    if (mj.contains("scenarios")) d.scenarios = mj["scenarios"].get<std::vector<std::string>>();
    d.runtime = mj.value("runtime", "");
    if (mj.contains("platforms")) d.platforms = mj["platforms"].get<std::vector<std::string>>();
    if (mj.contains("hardware")) d.hardware = mj["hardware"].get<std::vector<std::string>>();
    d.source_url = mj.value("source_url", "");
    d.license = mj.value("license", "");
    d.license_checked = mj.value("license_checked", false);
    d.license_notes = mj.value("license_notes", "");
    if (mj.contains("accuracy") && mj["accuracy"].is_object()) {
      const auto& a = mj["accuracy"];
      d.accuracy.dataset = a.value("dataset", "");
      d.accuracy.cer = a.value("cer", -1.0);
      d.accuracy.wer = a.value("wer", -1.0);
      d.accuracy.samples = a.value("samples", 0);
    }
    if (mj.contains("speed") && mj["speed"].is_object()) {
      d.speed.hardware = mj["speed"].value("hardware", "");
      d.speed.ms_per_page = mj["speed"].value("ms_per_page", -1.0);
    }
    d.memory_mb = mj.value("memory_mb", 0);
    d.vram_mb = mj.value("vram_mb", 0);
    d.status = mj.value("status", "candidate");
    d.notes = mj.value("notes", "");
    reg.add(d);
  }
  return reg;
}

ModelRegistry ModelRegistry::from_file(const std::string& path) {
  std::ifstream in(path);
  if (!in) throw std::runtime_error("cannot open model registry: " + path);
  std::stringstream ss;
  ss << in.rdbuf();
  return from_json(ss.str());
}

std::string ModelRegistry::to_json(int indent) const {
  json root;
  json arr = json::array();
  for (const auto& d : models_) {
    json mj;
    mj["id"] = d.id;
    mj["name"] = d.name;
    mj["version"] = d.version;
    mj["category"] = d.category;
    json files = json::array();
    for (const auto& f : d.files) {
      json fj = {{"name", f.name}, {"size_bytes", f.size_bytes}, {"sha256", f.sha256}};
      if (!f.url.empty()) fj["url"] = f.url;
      files.push_back(std::move(fj));
    }
    mj["files"] = files;
    mj["languages"] = d.languages;
    mj["scenarios"] = d.scenarios;
    mj["runtime"] = d.runtime;
    mj["platforms"] = d.platforms;
    mj["hardware"] = d.hardware;
    mj["source_url"] = d.source_url;
    mj["license"] = d.license;
    mj["license_checked"] = d.license_checked;
    mj["license_notes"] = d.license_notes;
    mj["accuracy"] = {{"dataset", d.accuracy.dataset},
                      {"cer", d.accuracy.cer},
                      {"wer", d.accuracy.wer},
                      {"samples", d.accuracy.samples}};
    mj["speed"] = {{"hardware", d.speed.hardware}, {"ms_per_page", d.speed.ms_per_page}};
    mj["memory_mb"] = d.memory_mb;
    mj["vram_mb"] = d.vram_mb;
    mj["status"] = d.status;
    mj["notes"] = d.notes;
    arr.push_back(mj);
  }
  root["models"] = arr;
  return root.dump(indent);
}

void ModelRegistry::add(const ModelDescriptor& descriptor) {
  for (auto& existing : models_) {
    if (existing.id == descriptor.id) {
      existing = descriptor;
      return;
    }
  }
  models_.push_back(descriptor);
}

const ModelDescriptor* ModelRegistry::find(const std::string& id) const {
  for (const auto& m : models_) {
    if (m.id == id) return &m;
  }
  return nullptr;
}

std::vector<ModelDescriptor> ModelRegistry::list() const { return models_; }

std::vector<ModelDescriptor> ModelRegistry::by_category(const std::string& category) const {
  std::vector<ModelDescriptor> out;
  for (const auto& m : models_) {
    if (m.category == category) out.push_back(m);
  }
  return out;
}

bool ModelRegistry::is_deployable(const std::string& id) const {
  const auto* d = find(id);
  if (!d) return false;
  return validate_descriptor(*d).empty();
}

}  // namespace ocrpro::ml
