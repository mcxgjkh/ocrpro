#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ocrpro::exporter {

/// Minimal writer for ZIP archives using DEFLATE (zlib). Used by the DOCX exporter.
class ZipWriter {
 public:
  /// Add a file. Paths use forward slashes and no leading slash.
  void add_file(const std::string& path, const std::string& content);
  /// Finalize archive and return bytes. The writer must not be reused afterwards.
  std::vector<uint8_t> finish();

 private:
  struct Entry {
    std::string path;
    std::vector<uint8_t> compressed;
    uint32_t crc = 0;
    uint32_t uncompressed_size = 0;
    uint16_t method = 0;
    uint32_t offset = 0;
  };
  std::vector<Entry> entries_;
  std::vector<uint8_t> buffer_;
  bool finished_ = false;
};

/// Convenience: write ZIP archive to disk. Throws std::runtime_error on I/O error.
void write_zip_file(const std::string& path, const std::vector<uint8_t>& bytes);

}  // namespace ocrpro::exporter
