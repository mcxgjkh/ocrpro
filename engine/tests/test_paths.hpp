#pragma once

#include <filesystem>
#include <string>

namespace ocrpro::test {

/// Cross-platform temporary file path (writeable on Windows and Unix).
inline std::string temp_path(const std::string& filename) {
  return (std::filesystem::temp_directory_path() / filename).string();
}

}  // namespace ocrpro::test
