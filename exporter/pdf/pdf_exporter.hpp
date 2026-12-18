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
  /// Required when fidelity = true.
  std::vector<image::Image> page_images;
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
