#include "interfaces/recognition.hpp"

namespace ocrpro::recognition {

void BackendRegistry::register_backend(const std::string& name, Factory factory) {
  factories_[name] = std::move(factory);
}

std::unique_ptr<IRecognitionEngine> BackendRegistry::create(const std::string& name) const {
  const auto it = factories_.find(name);
  if (it == factories_.end()) return nullptr;
  return it->second();
}

std::vector<std::string> BackendRegistry::names() const {
  std::vector<std::string> out;
  out.reserve(factories_.size());
  for (const auto& [name, _] : factories_) out.push_back(name);
  return out;
}

bool BackendRegistry::contains(const std::string& name) const {
  return factories_.find(name) != factories_.end();
}

}  // namespace ocrpro::recognition
