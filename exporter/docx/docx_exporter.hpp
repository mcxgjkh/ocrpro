#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "document/odm.hpp"

namespace ocrpro::exporter {

struct DocxExportOptions {
  /// true = position each block at its original page coordinates using text frames.
  bool preserve_layout = false;
  /// Confidence review highlights are excluded by default (Chapter 10.3).
  bool include_review_highlights = false;
  /// Embed cropped page images for Image blocks when the original image is reachable.
  bool embed_images = true;
  /// Base directory for relative `page.original_image` paths; export_docx defaults to
  /// the output file's directory when empty.
  std::string image_root;
};

struct ExportResult {
  bool ok = false;
  std::string error;
  std::string output_path;
  uint64_t bytes_written = 0;
};

/// Render word/document.xml content (exposed for tests and XML diagnostics).
std::string build_document_xml(const odm::Document& doc, const DocxExportOptions& options = {});

/// Build a real editable DOCX archive (Office Open XML) in memory.
std::vector<uint8_t> build_docx(const odm::Document& doc, const DocxExportOptions& options = {});

/// Write DOCX to disk. Never throws for expected I/O errors; check `ok`.
ExportResult export_docx(const odm::Document& doc, const std::string& output_path,
                         const DocxExportOptions& options = {});

}  // namespace ocrpro::exporter
