#include "image/image.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>

#include <stb_image.h>
#include <stb_image_write.h>

namespace ocrpro::image {

Image::Image(int w, int h, int c, uint8_t fill)
    : width(w), height(h), channels(c), data(static_cast<size_t>(std::max(0, w)) *
                                                 static_cast<size_t>(std::max(0, h)) *
                                                 static_cast<size_t>(std::max(0, c)),
                                             fill) {}

namespace {

void png_write_callback(void* context, void* data, int size) {
  auto* out = static_cast<std::vector<uint8_t>*>(context);
  const auto* bytes = static_cast<const uint8_t*>(data);
  out->insert(out->end(), bytes, bytes + size);
}

}  // namespace

Image load(const std::string& path) {
  int w = 0, h = 0, c = 0;
  unsigned char* pixels = stbi_load(path.c_str(), &w, &h, &c, 0);
  if (!pixels) {
    throw std::runtime_error("failed to load image: " + path);
  }
  Image img;
  try {
    img = from_raw(w, h, c, std::vector<uint8_t>(pixels, pixels + static_cast<size_t>(w) * h * c));
  } catch (...) {
    stbi_image_free(pixels);
    throw;
  }
  stbi_image_free(pixels);
  return img;
}

void save_png(const std::string& path, const Image& img) {
  if (img.empty()) throw std::runtime_error("cannot save empty image");
  if (!stbi_write_png(path.c_str(), img.width, img.height, img.channels, img.data.data(),
                      img.width * img.channels)) {
    throw std::runtime_error("failed to write PNG: " + path);
  }
}

std::vector<uint8_t> encode_png(const Image& img) {
  if (img.empty()) throw std::runtime_error("cannot encode empty image");
  std::vector<uint8_t> out;
  stbi_write_png_to_func(png_write_callback, &out, img.width, img.height, img.channels,
                         img.data.data(), img.width * img.channels);
  if (out.empty()) throw std::runtime_error("PNG encoding failed");
  return out;
}

Image from_raw(int width, int height, int channels, std::vector<uint8_t> bytes) {
  if (width <= 0 || height <= 0) throw std::invalid_argument("image dimensions must be positive");
  if (channels != 1 && channels != 3 && channels != 4) {
    throw std::invalid_argument("image channels must be 1, 3 or 4");
  }
  const size_t expected = static_cast<size_t>(width) * static_cast<size_t>(height) *
                          static_cast<size_t>(channels);
  if (bytes.size() != expected) {
    throw std::invalid_argument("pixel buffer size does not match dimensions");
  }
  Image img;
  img.width = width;
  img.height = height;
  img.channels = channels;
  img.data = std::move(bytes);
  return img;
}

Image to_gray(const Image& img) {
  if (img.empty()) return {};
  if (img.channels == 1) return img.clone();
  Image out(img.width, img.height, 1);
  for (size_t i = 0; i < img.pixel_count(); ++i) {
    const uint8_t* p = img.data.data() + i * img.channels;
    const double luma = 0.299 * p[0] + 0.587 * p[1] + 0.114 * p[2];
    out.data[i] = static_cast<uint8_t>(std::lround(std::min(255.0, std::max(0.0, luma))));
  }
  return out;
}

Image resize(const Image& img, int new_width, int new_height) {
  if (img.empty()) return {};
  if (new_width <= 0 || new_height <= 0) throw std::invalid_argument("bad resize target");
  if (img.width == new_width && img.height == new_height) return img.clone();
  Image out(new_width, new_height, img.channels);
  const double sx = static_cast<double>(img.width) / new_width;
  const double sy = static_cast<double>(img.height) / new_height;
  for (int y = 0; y < new_height; ++y) {
    const double fy = (y + 0.5) * sy - 0.5;
    const int y0 = static_cast<int>(std::floor(fy));
    const double wy = fy - y0;
    const int y1 = std::min(img.height - 1, std::max(0, y0 + 1));
    const int cy0 = std::min(img.height - 1, std::max(0, y0));
    for (int x = 0; x < new_width; ++x) {
      const double fx = (x + 0.5) * sx - 0.5;
      const int x0 = static_cast<int>(std::floor(fx));
      const double wx = fx - x0;
      const int x1 = std::min(img.width - 1, std::max(0, x0 + 1));
      const int cx0 = std::min(img.width - 1, std::max(0, x0));
      for (int c = 0; c < img.channels; ++c) {
        const double v00 = img.pixel(cx0, cy0)[c];
        const double v10 = img.pixel(x1, cy0)[c];
        const double v01 = img.pixel(cx0, y1)[c];
        const double v11 = img.pixel(x1, y1)[c];
        const double top = v00 * (1 - wx) + v10 * wx;
        const double bottom = v01 * (1 - wx) + v11 * wx;
        const double v = top * (1 - wy) + bottom * wy;
        out.pixel(x, y)[c] = static_cast<uint8_t>(std::lround(std::min(255.0, std::max(0.0, v))));
      }
    }
  }
  return out;
}

}  // namespace ocrpro::image
