#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "model_manager/model_registry.hpp"

namespace ocrpro::ml {

struct DiskSpaceInfo {
  uint64_t available_bytes = 0;
  uint64_t total_bytes = 0;
};

struct InstallResult {
  bool ok = false;
  std::string error;
  std::string installed_path;
};

/// Local model storage with:
///   - user-selectable root directory (multi-disk friendly)
///   - SHA-256 verification of every file after copy (no unverified install)
///   - version directories, CURRENT pointer, history stack for rollback
///   - disk free space checks (no artificial quota, but never install without space)
/// Layout: <root>/Models/<category>/<id>/<version>/<file>
///         <root>/Cache/  <root>/Logs/  <root>/Backups/
class ModelStore {
 public:
  explicit ModelStore(std::string root_dir);

  const std::string& root() const { return root_; }
  static constexpr uint64_t kDefaultReserveBytes = 64ull * 1024 * 1024;

  std::string model_root(const std::string& id) const;
  std::string version_dir(const std::string& id, const std::string& version) const;

  DiskSpaceInfo disk_space() const;
  bool has_enough_space(uint64_t required_bytes,
                        uint64_t reserve_bytes = kDefaultReserveBytes) const;

  static bool verify_file_sha256(const std::string& path, const std::string& expected_sha256);

  /// Install a single-file model from an existing file. Copies into a `.part` file,
  /// verifies SHA-256, then atomically renames. Never leaves an unverified file as
  /// an installed version.
  InstallResult install_file(const ModelDescriptor& descriptor, const std::string& version,
                             const std::string& source_file);

  /// Install a multi-file model from a directory containing all files named in the
  /// descriptor. Each file is copied, verified and renamed independently.
  InstallResult install_from_dir(const ModelDescriptor& descriptor, const std::string& version,
                                 const std::string& source_dir);

  bool is_installed(const std::string& id, const std::string& version) const;
  bool verify_installed(const ModelDescriptor& descriptor, const std::string& version) const;

  std::vector<std::string> installed_versions(const std::string& id) const;
  std::string current_version(const std::string& id) const;
  bool activate(const std::string& id, const std::string& version);
  /// Switch back to the previously active version. Returns false when no history.
  bool rollback(const std::string& id);
  /// Remove a non-active version. Refuses to delete the active version or user docs.
  bool remove_version(const std::string& id, const std::string& version, std::string* error = nullptr);

  /// Version-tagged cache key: changing the model version invalidates cached results.
  static std::string cache_key(const std::string& model_id, const std::string& model_version);

 private:
  std::string root_;
  std::string category_dir(const ModelDescriptor& d) const;
  std::vector<std::string> read_history(const std::string& id) const;
  void write_history(const std::string& id, const std::vector<std::string>& history) const;
  bool write_current(const std::string& id, const std::string& version) const;
};

}  // namespace ocrpro::ml
