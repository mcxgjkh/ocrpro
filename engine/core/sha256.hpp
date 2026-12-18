#pragma once

#include <cstdint>
#include <string>

namespace ocrpro {

/// SHA-256 of a byte range, lowercase hex.
std::string sha256_hex(const uint8_t* data, size_t size);
/// SHA-256 of a byte string, lowercase hex.
std::string sha256_hex(const std::string& data);
/// SHA-256 of a file on disk, lowercase hex. Throws std::runtime_error on I/O error.
std::string sha256_file_hex(const std::string& path);

}  // namespace ocrpro
