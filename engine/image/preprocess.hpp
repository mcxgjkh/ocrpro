#pragma once

#include <string>
#include <vector>

#include "image/image.hpp"

namespace ocrpro::image {

/// Preprocessing options. None of these operations ever modify the source image:
/// every function returns a new buffer.
struct PreprocessOptions {
  bool grayscale = true;
  double rotate_degrees = 0.0;       // clockwise, arbitrary angle
  bool auto_deskew = false;
  bool remove_shadows = false;
  int shadow_window = 31;            // odd, background estimation window
  double brightness = 0.0;           // additive offset in [-1, 1] * 255
  double contrast = 1.0;             // multiplicative factor
  bool denoise = false;
  double sharpen_amount = 0.0;       // 0 = off
  bool binarize = false;             // false keeps grayscale
  bool adaptive_threshold = true;    // used when binarize = true
  int adaptive_block = 31;           // odd local window
  double adaptive_c = 10.0;          // threshold offset
  bool crop_to_content = false;      // crop to detected document/ink bounds
};

struct PreprocessResult {
  Image image;                 // processed image (never aliases the source)
  double deskew_angle = 0.0;   // degrees actually rotated (0 when disabled)
  Rect content_bounds;         // bounds in processed coordinates (full image if not cropped)
  /// Affine map from original input pixels to processed output pixels (rotation + crop).
  Affine original_to_processed;
};

/// Run the configured pipeline on a grayscale or color image.
PreprocessResult preprocess(const Image& source, const PreprocessOptions& options);

Image rotate(const Image& img, double degrees_clockwise);
Image crop(const Image& img, int x, int y, int w, int h);
Image adjust_brightness_contrast(const Image& img, double brightness, double contrast);
/// Flatten uneven illumination: pixel = pixel / blurred_background * 255.
Image remove_shadows(const Image& gray, int window = 31);
Image median_denoise(const Image& gray);
Image unsharp_mask(const Image& gray, double amount);

/// Global Otsu threshold. Returns threshold in [0, 255].
int otsu_threshold(const Image& gray);
/// Adaptive mean threshold using an integral image. Block size is forced odd.
Image adaptive_threshold(const Image& gray, int block_size = 31, double c = 10.0);
/// Binarize with a fixed threshold (pixel > threshold -> 255, else 0).
Image threshold(const Image& gray, int thresh);

/// Estimate skew in degrees (positive = clockwise) using projection profiles.
/// Returns 0 when the image has too little ink to decide.
double estimate_skew_angle(const Image& gray, double max_degrees = 8.0, double step = 0.5);

/// Detect the dominant page/ink bounding box (uses Otsu + row/col projections).
/// Returns an empty rect when no meaningful content is found.
Rect detect_content_bounds(const Image& gray, int padding = 8);

/// Perspective warp: maps source quad [tl, tr, br, bl] to an output rectangle of
/// `out_width` x `out_height`. Uses a homography with bilinear sampling.
Image perspective_warp(const Image& img, const std::vector<Point>& quad, int out_width,
                       int out_height);

/// Estimate page orientation from ink projections. Returns 0 or 90 (clockwise degrees
/// needed to make text horizontal).
int detect_orientation(const Image& gray);

/// One tile of a high-resolution page. `overlap` pixels overlap neighbours so text
/// cut at tile boundaries is still fully visible in at least one tile.
struct Tile {
  Rect rect;          // tile rect in full-image coordinates
  int row = 0;
  int col = 0;
};

/// Split a page into bounded tiles; when the page fits in max_side a single tile is
/// returned. Coordinates emitted inside a tile must be offset by rect.x/rect.y and
/// merged with IoU-based deduplication (see merge_tile_boxes).
std::vector<Tile> plan_tiles(int width, int height, int max_side = 1280, int overlap = 64);

/// Merge boxes found on tiles back into full-page coordinates, deduplicating
/// overlapping detections with IoU >= threshold (keeps the higher-score box).
struct ScoredBox {
  Rect rect;
  double score = 0.0;
};
std::vector<Rect> merge_tile_boxes(const std::vector<Tile>& tiles,
                                   const std::vector<std::vector<ScoredBox>>& tile_boxes,
                                   double iou_threshold = 0.5);

}  // namespace ocrpro::image
