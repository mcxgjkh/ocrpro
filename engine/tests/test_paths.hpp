#pragma once

#include <filesystem>
#include <string>

namespace ocrpro::test {

/// Repo-relative path resolved from the configured source root (ctest runs in build/).
inline std::string repo_path(const std::string& relative) {
#ifdef OCRPRO_REPO_ROOT
  return (std::filesystem::path(OCRPRO_REPO_ROOT) / relative).string();
#else
  return relative;
#endif
}

/// Cross-platform temporary file path (writeable on Windows and Unix).
inline std::string temp_path(const std::string& filename) {
  return (std::filesystem::temp_directory_path() / filename).string();
}

}  // namespace ocrpro::test
