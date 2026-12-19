#pragma once

#include <string>
#include <vector>

namespace ocrpro::pdf {

/// Result of a lightweight native text-layer extraction.
struct TextLayer {
  bool ok = false;
  /// Text of each content stream that carried text operators (one entry per page for
  /// ordinary single-content-stream pages, separated by form-feed in `joined()`).
  std::vector<std::string> pages;
  /// Total decoded characters (useful for callers deciding text-layer vs OCR fallback).
  size_t char_count = 0;

  std::string joined() const;
};

/// Extracts text from a PDF's native text layer without rendering. Supports
/// FlateDecode streams, ToUnicode CMaps (bfchar/bfrange) and Tj/TJ/'/" operators.
/// Encrypted PDFs, CID fonts without ToUnicode and complex layouts are not guaranteed;
/// callers should fall back to page rendering + OCR when the result looks poor.
TextLayer extract_text_layer(const std::string& pdf_bytes);
TextLayer extract_text_layer_from_file(const std::string& path);

}  // namespace ocrpro::pdf
