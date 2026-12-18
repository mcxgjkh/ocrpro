#include "model_manager/model_store.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

#include "core/sha256.hpp"

namespace ocrpro::ml {

namespace fs = std::filesystem;

ModelStore::ModelStore(std::string root_dir) : root_(std::move(root_dir)) {}

std::string ModelStore::category_dir(const ModelDescriptor& d) const {
  const std::string cat = d.category.empty() ? "General" : d.category;
  return (fs::path(root_) / "Models" / cat).string();
}

std::string ModelStore::model_root(const std::string& id) const {
  std::error_code ec;
  const fs::path models = fs::path(root_) / "Models";
  if (!fs::exists(models, ec)) return {};
  for (const auto& entry : fs::directory_iterator(models, ec)) {
    if (!entry.is_directory()) continue;
    const fs::path candidate = entry.path() / id;
    if (fs::exists(candidate, ec)) return candidate.string();
  }
  return {};
}

std::string ModelStore::version_dir(const std::string& id, const std::string& version) const {
  const std::string mroot = model_root(id);
  if (mroot.empty()) return {};
  return (fs::path(mroot) / version).string();
}

DiskSpaceInfo ModelStore::disk_space() const {
  DiskSpaceInfo info;
  std::error_code ec;
  fs::path probe = fs::path(root_);
  while (!probe.empty() && !fs::exists(probe, ec)) {
    const fs::path parent = probe.parent_path();
    if (parent == probe) break;
    probe = parent;
  }
  const auto space = fs::space(probe, ec);
  if (!ec) {
    info.available_bytes = static_cast<uint64_t>(space.available);
    info.total_bytes = static_cast<uint64_t>(space.capacity);
  }
  return info;
}

bool ModelStore::has_enough_space(uint64_t required_bytes, uint64_t reserve_bytes) const {
  const auto info = disk_space();
  if (info.total_bytes == 0) return false;
  if (required_bytes > info.available_bytes) return false;
  // Guard against overflow when adding the reserve.
  if (reserve_bytes > 0 && info.available_bytes - required_bytes < reserve_bytes) return false;
  return true;
}

bool ModelStore::verify_file_sha256(const std::string& path, const std::string& expected) {
  try {
    return sha256_file_hex(path) == expected;
  } catch (...) {
    return false;
  }
}

namespace {

InstallResult copy_and_verify(const fs::path& source, const fs::path& dest, const std::string& sha) {
  InstallResult result;
  std::error_code ec;
  fs::create_directories(dest.parent_path(), ec);
  if (ec) {
    result.error = "cannot create directory: " + ec.message();
    return result;
  }
  const fs::path part = dest.string() + ".part";
  fs::copy_file(source, part, fs::copy_options::overwrite_existing, ec);
  if (ec) {
    result.error = "copy failed: " + ec.message();
    return result;
  }
  if (!ModelStore::verify_file_sha256(part.string(), sha)) {
    fs::remove(part, ec);
    result.error = "sha256 mismatch for " + dest.filename().string();
    return result;
  }
  fs::rename(part, dest, ec);
  if (ec) {
    fs::remove(part, ec);
    result.error = "rename failed: " + ec.message();
    return result;
  }
  result.ok = true;
  return result;
}

}  // namespace

InstallResult ModelStore::install_file(const ModelDescriptor& descriptor,
                                       const std::string& version,
                                       const std::string& source_file) {
  InstallResult result;
  if (descriptor.files.empty()) {
    result.error = "descriptor has no files";
    return result;
  }
  const uint64_t required = descriptor.files.front().size_bytes;
  if (!has_enough_space(required)) {
    result.error = "insufficient disk space";
    return result;
  }
  const fs::path target_dir = fs::path(category_dir(descriptor)) / descriptor.id / version;
  std::error_code exists_ec;
  const bool existed_before = fs::exists(target_dir, exists_ec);
  const fs::path dest = target_dir / descriptor.files.front().name;
  result = copy_and_verify(source_file, dest, descriptor.files.front().sha256);
  if (!result.ok) {
    std::error_code cleanup_ec;
    if (!existed_before) fs::remove_all(target_dir, cleanup_ec);
    return result;
  }
  result.installed_path = target_dir.string();
  // Remember descriptor for auditing (do not overwrite active pointer automatically).
  std::ofstream manifest(target_dir / "manifest.txt");
  manifest << "id=" << descriptor.id << "\nversion=" << version << "\n";
  return result;
}

InstallResult ModelStore::install_from_dir(const ModelDescriptor& descriptor,
                                           const std::string& version,
                                           const std::string& source_dir) {
  InstallResult result;
  if (descriptor.files.empty()) {
    result.error = "descriptor has no files";
    return result;
  }
  if (!has_enough_space(descriptor.total_size_bytes())) {
    result.error = "insufficient disk space";
    return result;
  }
  const fs::path target_dir = fs::path(category_dir(descriptor)) / descriptor.id / version;
  std::error_code exists_ec;
  const bool existed_before = fs::exists(target_dir, exists_ec);
  auto cleanup = [&]() {
    std::error_code cleanup_ec;
    if (!existed_before) fs::remove_all(target_dir, cleanup_ec);
  };
  for (const auto& f : descriptor.files) {
    const fs::path src = fs::path(source_dir) / f.name;
    if (!fs::exists(src)) {
      result.error = "missing source file: " + f.name;
      cleanup();
      return result;
    }
    const fs::path dest = target_dir / f.name;
    const auto one = copy_and_verify(src, dest, f.sha256);
    if (!one.ok) {
      cleanup();
      return one;
    }
  }
  result.ok = true;
  result.installed_path = target_dir.string();
  return result;
}

bool ModelStore::is_installed(const std::string& id, const std::string& version) const {
  const std::string dir = version_dir(id, version);
  std::error_code ec;
  return !dir.empty() && fs::is_directory(dir, ec);
}

bool ModelStore::verify_installed(const ModelDescriptor& descriptor,
                                  const std::string& version) const {
  const std::string dir = version_dir(descriptor.id, version);
  if (dir.empty()) return false;
  for (const auto& f : descriptor.files) {
    const std::string path = (fs::path(dir) / f.name).string();
    if (!verify_file_sha256(path, f.sha256)) return false;
  }
  return !descriptor.files.empty();
}

std::vector<std::string> ModelStore::installed_versions(const std::string& id) const {
  std::vector<std::string> out;
  const std::string mroot = model_root(id);
  if (mroot.empty()) return out;
  std::error_code ec;
  for (const auto& entry : fs::directory_iterator(mroot, ec)) {
    if (entry.is_directory()) out.push_back(entry.path().filename().string());
  }
  std::sort(out.begin(), out.end());
  return out;
}

std::string ModelStore::current_version(const std::string& id) const {
  const std::string mroot = model_root(id);
  if (mroot.empty()) return {};
  std::ifstream in(fs::path(mroot) / "CURRENT");
  std::string v;
  std::getline(in, v);
  return v;
}

bool ModelStore::write_current(const std::string& id, const std::string& version) const {
  const std::string mroot = model_root(id);
  if (mroot.empty()) return false;
  std::ofstream out(fs::path(mroot) / "CURRENT", std::ios::trunc);
  if (!out) return false;
  out << version << "\n";
  return static_cast<bool>(out);
}

std::vector<std::string> ModelStore::read_history(const std::string& id) const {
  std::vector<std::string> history;
  const std::string mroot = model_root(id);
  if (mroot.empty()) return history;
  std::ifstream in(fs::path(mroot) / "HISTORY");
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty()) history.push_back(line);
  }
  return history;
}

void ModelStore::write_history(const std::string& id,
                               const std::vector<std::string>& history) const {
  const std::string mroot = model_root(id);
  if (mroot.empty()) return;
  std::ofstream out(fs::path(mroot) / "HISTORY", std::ios::trunc);
  for (const auto& h : history) out << h << "\n";
}

bool ModelStore::activate(const std::string& id, const std::string& version) {
  if (!is_installed(id, version)) return false;
  const std::string current = current_version(id);
  if (current != version && !current.empty()) {
    auto history = read_history(id);
    history.push_back(current);
    write_history(id, history);
  }
  return write_current(id, version);
}

bool ModelStore::rollback(const std::string& id) {
  auto history = read_history(id);
  if (history.empty()) return false;
  const std::string previous = history.back();
  if (!is_installed(id, previous)) {
    history.pop_back();
    write_history(id, history);
    return false;
  }
  history.pop_back();
  write_history(id, history);
  return write_current(id, previous);
}

bool ModelStore::remove_version(const std::string& id, const std::string& version,
                                std::string* error) {
  if (current_version(id) == version) {
    if (error) *error = "refusing to remove the active model version";
    return false;
  }
  const std::string dir = version_dir(id, version);
  if (dir.empty()) {
    if (error) *error = "version not installed";
    return false;
  }
  std::error_code ec;
  fs::remove_all(dir, ec);
  if (ec) {
    if (error) *error = ec.message();
    return false;
  }
  return true;
}

std::string ModelStore::cache_key(const std::string& model_id, const std::string& model_version) {
  return model_id + "@" + model_version;
}

}  // namespace ocrpro::ml
