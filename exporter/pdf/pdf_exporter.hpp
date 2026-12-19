#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "document/odm.hpp"
#include "exporter/docx/docx_exporter.hpp"
#include "image/image.hpp"

namespace ocrpro::exporter {

struct PdfExportOptions {
  /// false = reflowed text PDF; true = original page images + invisible searchable text layer.
  bool fidelity = false;
  /// Confidence review highlighting is never drawn in exports.
  bool include_review_highlights = false;
  /// Page images used as backgrounds in fidelity mode; index matches page.index.
  /// Required when fidelity = true. In text mode they may also supply pixels for
  /// cropping Image blocks; otherwise page.original_image (resolved via image_root)
  /// is loaded.
  std::vector<image::Image> page_images;
  /// Text mode: embed cropped page images for ODM Image blocks when the page image is
  /// reachable (default true). When false or unavailable a placeholder text is used.
  bool embed_images = true;
  /// Base directory for relative `page.original_image` paths (text mode image blocks).
  std::string image_root;
  /// Optional TrueType (.ttf/.ttc) font with CJK glyphs (`glyf` outlines). When set and
  /// loadable, a glyph subset is embedded (CIDFontType2/Identity-H) so the PDF does not
  /// depend on reader-installed CJK fonts. Empty or unreadable falls back to STSong-Light.
  std::string font_path;
};

struct PdfExportResult {
  bool ok = false;
  std::string error;
  std::string output_path;
  uint64_t bytes_written = 0;
};

std::vector<uint8_t> build_pdf(const odm::Document& doc, const PdfExportOptions& options = {});
PdfExportResult export_pdf(const odm::Document& doc, const std::string& output_path,
                           const PdfExportOptions& options = {});

}  // namespace ocrpro::exporter
