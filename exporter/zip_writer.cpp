#include "exporter/zip_writer.hpp"

#include <cstring>
#include <fstream>
#include <stdexcept>

#include <zlib.h>

namespace ocrpro::exporter {

namespace {

void put16(std::vector<uint8_t>& out, uint16_t v) {
  out.push_back(static_cast<uint8_t>(v & 0xff));
  out.push_back(static_cast<uint8_t>((v >> 8) & 0xff));
}

void put32(std::vector<uint8_t>& out, uint32_t v) {
  out.push_back(static_cast<uint8_t>(v & 0xff));
  out.push_back(static_cast<uint8_t>((v >> 8) & 0xff));
  out.push_back(static_cast<uint8_t>((v >> 16) & 0xff));
  out.push_back(static_cast<uint8_t>((v >> 24) & 0xff));
}

}  // namespace

void ZipWriter::add_file(const std::string& path, const std::string& content) {
  if (finished_) throw std::logic_error("ZipWriter already finished");
  Entry e;
  e.path = path;
  e.uncompressed_size = static_cast<uint32_t>(content.size());
  e.crc = static_cast<uint32_t>(crc32(0L, reinterpret_cast<const Bytef*>(content.data()),
                                      static_cast<uInt>(content.size())));

  // Raw DEFLATE stream (negative window bits = no zlib header/trailer).
  z_stream strm{};
  if (deflateInit2(&strm, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
    throw std::runtime_error("zlib deflateInit2 failed");
  }
  e.compressed.resize(deflateBound(&strm, static_cast<uLong>(content.size())) + 16);
  strm.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(content.data()));
  strm.avail_in = static_cast<uInt>(content.size());
  strm.next_out = e.compressed.data();
  strm.avail_out = static_cast<uInt>(e.compressed.size());
  const int rc = deflate(&strm, Z_FINISH);
  const size_t produced = strm.total_out;
  deflateEnd(&strm);
  if (rc != Z_STREAM_END) throw std::runtime_error("zlib deflate failed");
  e.compressed.resize(produced);
  e.method = 8;
  if (e.compressed.size() >= content.size()) {
    // Storing is smaller for tiny/incompressible entries.
    e.compressed.assign(content.begin(), content.end());
    e.method = 0;
  }

  e.offset = static_cast<uint32_t>(buffer_.size());
  // Local file header
  put32(buffer_, 0x04034b50);
  put16(buffer_, 20);              // version needed
  put16(buffer_, 0x0800);          // UTF-8 filename flag
  put16(buffer_, e.method);
  put16(buffer_, 0);               // mod time
  put16(buffer_, 0x5421);          // mod date (fixed, deterministic)
  put32(buffer_, e.crc);
  put32(buffer_, static_cast<uint32_t>(e.compressed.size()));
  put32(buffer_, e.uncompressed_size);
  put16(buffer_, static_cast<uint16_t>(e.path.size()));
  put16(buffer_, 0);               // extra length
  buffer_.insert(buffer_.end(), e.path.begin(), e.path.end());
  buffer_.insert(buffer_.end(), e.compressed.begin(), e.compressed.end());
  entries_.push_back(std::move(e));
}

std::vector<uint8_t> ZipWriter::finish() {
  if (finished_) throw std::logic_error("ZipWriter already finished");
  finished_ = true;
  const uint32_t cd_start = static_cast<uint32_t>(buffer_.size());
  for (const auto& e : entries_) {
    put32(buffer_, 0x02014b50);
    put16(buffer_, 0x031e);        // version made by (Unix, 3.0)
    put16(buffer_, 20);            // version needed
    put16(buffer_, 0x0800);        // UTF-8 flag
    put16(buffer_, e.method);
    put16(buffer_, 0);
    put16(buffer_, 0x5421);
    put32(buffer_, e.crc);
    put32(buffer_, static_cast<uint32_t>(e.compressed.size()));
    put32(buffer_, e.uncompressed_size);
    put16(buffer_, static_cast<uint16_t>(e.path.size()));
    put16(buffer_, 0);             // extra
    put16(buffer_, 0);             // comment
    put16(buffer_, 0);             // disk number
    put16(buffer_, 0);             // internal attrs
    put32(buffer_, 0);             // external attrs
    put32(buffer_, e.offset);
    buffer_.insert(buffer_.end(), e.path.begin(), e.path.end());
  }
  const uint32_t cd_size = static_cast<uint32_t>(buffer_.size()) - cd_start;
  // End of central directory
  put32(buffer_, 0x06054b50);
  put16(buffer_, 0);
  put16(buffer_, 0);
  put16(buffer_, static_cast<uint16_t>(entries_.size()));
  put16(buffer_, static_cast<uint16_t>(entries_.size()));
  put32(buffer_, cd_size);
  put32(buffer_, cd_start);
  put16(buffer_, 0);
  return buffer_;
}

void write_zip_file(const std::string& path, const std::vector<uint8_t>& bytes) {
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) throw std::runtime_error("cannot open ZIP output: " + path);
  out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  if (!out) throw std::runtime_error("failed writing ZIP output: " + path);
}

}  // namespace ocrpro::exporter
