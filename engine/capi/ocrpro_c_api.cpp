#include "capi/ocrpro_c_api.h"

#include <cstdlib>
#include <cstring>
#include <exception>
#include <string>
#include <vector>

#include "document/odm.hpp"
#include "exporter/docx/docx_exporter.hpp"
#include "exporter/pdf/pdf_exporter.hpp"
#include "image/image.hpp"

struct OcrproDocument {
  ocrpro::odm::Document doc;
};

namespace {

thread_local std::string g_last_error;

void set_error(const std::string& message) { g_last_error = message; }
void clear_error() { g_last_error.clear(); }

char* copy_string(const std::string& s) {
  char* out = static_cast<char*>(std::malloc(s.size() + 1));
  if (!out) return nullptr;
  std::memcpy(out, s.data(), s.size());
  out[s.size()] = '\0';
  return out;
}

}  // namespace

extern "C" {

const char* ocrpro_version(void) { return "0.1.0"; }

const char* ocrpro_last_error(void) { return g_last_error.c_str(); }

OcrproDocument* ocrpro_document_create(void) {
  clear_error();
  try {
    return new OcrproDocument();
  } catch (const std::exception& e) {
    set_error(e.what());
    return nullptr;
  }
}

void ocrpro_document_destroy(OcrproDocument* doc) { delete doc; }

OcrproDocument* ocrpro_document_from_json(const char* json_utf8) {
  clear_error();
  if (!json_utf8) {
    set_error("json is null");
    return nullptr;
  }
  try {
    auto* wrapper = new OcrproDocument();
    wrapper->doc = ocrpro::odm::Document::from_json(json_utf8);
    return wrapper;
  } catch (const std::exception& e) {
    set_error(e.what());
    return nullptr;
  }
}

char* ocrpro_document_to_json(const OcrproDocument* doc, int indent) {
  clear_error();
  if (!doc) {
    set_error("document is null");
    return nullptr;
  }
  try {
    return copy_string(doc->doc.to_json(indent));
  } catch (const std::exception& e) {
    set_error(e.what());
    return nullptr;
  }
}

void ocrpro_free(void* ptr) { std::free(ptr); }

int ocrpro_document_apply_edit(OcrproDocument* doc, int page_index, const char* node_id,
                               const char* new_text_utf8) {
  clear_error();
  if (!doc || !node_id || !new_text_utf8) {
    set_error("invalid arguments");
    return 0;
  }
  return doc->doc.apply_edit(page_index, node_id, new_text_utf8) ? 1 : 0;
}

int ocrpro_document_confirm(OcrproDocument* doc, int page_index, const char* node_id) {
  clear_error();
  if (!doc || !node_id) {
    set_error("invalid arguments");
    return 0;
  }
  return doc->doc.confirm_node(page_index, node_id) ? 1 : 0;
}

int ocrpro_document_undo(OcrproDocument* doc) {
  clear_error();
  if (!doc) {
    set_error("document is null");
    return 0;
  }
  return doc->doc.undo_last_action() ? 1 : 0;
}

int ocrpro_document_page_count(const OcrproDocument* doc) {
  if (!doc) return -1;
  return static_cast<int>(doc->doc.pages.size());
}

int ocrpro_document_review_count(const OcrproDocument* doc) {
  if (!doc) return -1;
  return doc->doc.confidence_info.review_count;
}

int ocrpro_document_highlight_count(const OcrproDocument* doc) {
  if (!doc) return -1;
  return doc->doc.confidence_info.review_count;
}

int ocrpro_export_docx(const OcrproDocument* doc, const char* output_path, int preserve_layout,
                       int include_review_highlights) {
  clear_error();
  if (!doc || !output_path) {
    set_error("invalid arguments");
    return 0;
  }
  ocrpro::exporter::DocxExportOptions options;
  options.preserve_layout = preserve_layout != 0;
  options.include_review_highlights = include_review_highlights != 0;
  const auto result = ocrpro::exporter::export_docx(doc->doc, output_path, options);
  if (!result.ok) {
    set_error(result.error);
    return 0;
  }
  return 1;
}

int ocrpro_export_pdf(const OcrproDocument* doc, const char* output_path, int fidelity,
                      const char* const* page_image_paths, int page_image_count) {
  clear_error();
  if (!doc || !output_path) {
    set_error("invalid arguments");
    return 0;
  }
  try {
    ocrpro::exporter::PdfExportOptions options;
    options.fidelity = fidelity != 0;
    if (options.fidelity) {
      if (!page_image_paths || page_image_count < static_cast<int>(doc->doc.pages.size())) {
        set_error("fidelity PDF needs one page image per page");
        return 0;
      }
      for (int i = 0; i < page_image_count; ++i) {
        if (!page_image_paths[i]) {
          set_error("page image path is null");
          return 0;
        }
        options.page_images.push_back(ocrpro::image::load(page_image_paths[i]));
      }
    }
    const auto result = ocrpro::exporter::export_pdf(doc->doc, output_path, options);
    if (!result.ok) {
      set_error(result.error);
      return 0;
    }
    return 1;
  } catch (const std::exception& e) {
    set_error(e.what());
    return 0;
  }
}

}  // extern "C"
