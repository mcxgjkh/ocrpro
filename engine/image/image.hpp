#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core/types.hpp"

namespace ocrpro::image {

/// 8-bit image buffer. Channels are 1 (gray), 3 (RGB) or 4 (RGBA), interleaved.
struct Image {
  int width = 0;
  int height = 0;
  int channels = 0;
  std::vector<uint8_t> data;

  Image() = default;
  Image(int w, int h, int c, uint8_t fill = 0);

  bool empty() const { return width <= 0 || height <= 0 || channels <= 0; }
  size_t pixel_count() const { return static_cast<size_t>(width) * static_cast<size_t>(height); }
  size_t index(int x, int y) const { return (static_cast<size_t>(y) * width + x) * channels; }
  uint8_t* pixel(int x, int y) { return data.data() + index(x, y); }
  const uint8_t* pixel(int x, int y) const { return data.data() + index(x, y); }
  bool in_bounds(int x, int y) const { return x >= 0 && y >= 0 && x < width && y < height; }

  Image clone() const { return *this; }
};

/// Load PNG/JPEG/WEBP/BMP from disk. Throws std::runtime_error on failure.
Image load(const std::string& path);
/// Save PNG. Throws std::runtime_error on failure.
void save_png(const std::string& path, const Image& img);
/// Encode PNG to memory (useful for tests and platform bridges).
std::vector<uint8_t> encode_png(const Image& img);

/// Build from raw bytes (channels must be 1, 3 or 4 and size must match).
Image from_raw(int width, int height, int channels, std::vector<uint8_t> bytes);

/// Convert any channel layout to single-channel grayscale (Rec.601 luma).
Image to_gray(const Image& img);

/// Bilinear sampling on single-channel or multi-channel images.
Image resize(const Image& img, int new_width, int new_height);

}  // namespace ocrpro::image
