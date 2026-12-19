#include "capi/ocrpro_c_api.h"

#include <cstdlib>
#include <cmath>
#include <cstring>
#include <exception>
#include <string>
#include <vector>

#include "document/odm.hpp"
#include "exporter/docx/docx_exporter.hpp"
#include "exporter/pdf/pdf_exporter.hpp"
#include "formula/formula_recognizer.hpp"
#include "core/time_utils.hpp"
#include "image/image.hpp"
#include "confidence/calibration.hpp"
#include "pipeline/pipeline.hpp"
#include "pdf_text/pdf_text_extractor.hpp"
#include "recognition/onnx_recognition_engine.hpp"
#include "recognition/onnx_text_detector.hpp"

struct OcrproDocument {
  ocrpro::odm::Document doc;
};

struct OcrproEngine {
  std::unique_ptr<ocrpro::pipeline::OcrPipeline> pipeline;
};

struct OcrproFormulaRecognizer {
  std::unique_ptr<ocrpro::formula::OnnxFormulaRecognizer> recognizer;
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

OcrproEngine* ocrpro_engine_create_onnx(const char* det_model_path, const char* rec_model_path,
                                        int intra_op_threads) {
  return ocrpro_engine_create_onnx_ex(det_model_path, rec_model_path, intra_op_threads, "cpu", 1);
}

OcrproEngine* ocrpro_engine_create_onnx_ex(const char* det_model_path, const char* rec_model_path,
                                           int intra_op_threads, const char* provider_name,
                                           int allow_cpu_fallback) {
  clear_error();
  if (!det_model_path || !rec_model_path) {
    set_error("model paths are null");
    return nullptr;
  }
  try {
    std::string error;
    bool recognized = true;
    const auto provider = ocrpro::recognition::execution_provider_from_string(
        provider_name ? provider_name : "cpu", &recognized);
    if (!recognized) {
      set_error(std::string("unknown execution provider: ") + (provider_name ? provider_name : ""));
      return nullptr;
    }
    ocrpro::recognition::OnnxDetectorConfig det_config;
    det_config.model_path = det_model_path;
    det_config.intra_op_threads = intra_op_threads;
    det_config.provider = provider;
    det_config.allow_cpu_fallback = allow_cpu_fallback != 0;
    auto detector = ocrpro::recognition::OnnxTextDetector::create(det_config, &error);
    if (!detector) {
      set_error("detector: " + error);
      return nullptr;
    }
    ocrpro::recognition::OnnxRecognitionConfig rec_config;
    rec_config.model_path = rec_model_path;
    rec_config.intra_op_threads = intra_op_threads;
    rec_config.provider = provider;
    rec_config.allow_cpu_fallback = allow_cpu_fallback != 0;
    auto recognizer = ocrpro::recognition::OnnxRecognitionEngine::create(rec_config, &error);
    if (!recognizer) {
      set_error("recognizer: " + error);
      return nullptr;
    }
    ocrpro::pipeline::PipelineConfig config;
    config.calibrator = ocrpro::confidence::Calibrator("identity");
    ocrpro::pipeline::ModelBinding models;
    models.primary = std::shared_ptr<ocrpro::recognition::IRecognitionEngine>(std::move(recognizer));
    std::shared_ptr<ocrpro::detection::ITextDetector> shared_detector(std::move(detector));
    auto engine = std::make_unique<OcrproEngine>();
    engine->pipeline = std::make_unique<ocrpro::pipeline::OcrPipeline>(config, models, shared_detector);
    return engine.release();
  } catch (const std::exception& e) {
    set_error(e.what());
    return nullptr;
  }
}

void ocrpro_engine_destroy(OcrproEngine* engine) { delete engine; }

OcrproDocument* ocrpro_engine_process_images(OcrproEngine* engine, const char* const* image_paths,
                                             int image_count, const char* title_utf8) {
  clear_error();
  if (!engine || !engine->pipeline || !image_paths || image_count <= 0) {
    set_error("invalid arguments");
    return nullptr;
  }
  try {
    ocrpro::odm::Document doc;
    doc.metadata.title = title_utf8 ? title_utf8 : "OCR Pro note";
    doc.metadata.app_version = "0.1.0";
    doc.metadata.source_type = "image";
    doc.metadata.source_name = image_paths[0];
    doc.metadata.created_at = ocrpro::now_iso8601();
    doc.metadata.updated_at = doc.metadata.created_at;
    for (int i = 0; i < image_count; ++i) {
      if (!image_paths[i]) {
        set_error("image path is null");
        return nullptr;
      }
      const auto image = ocrpro::image::load(image_paths[i]);
      auto page = engine->pipeline->process_page(image, i, image_paths[i], "");
      doc.pages.push_back(std::move(page));
    }
    engine->pipeline->fill_engine_info(doc);
    ocrpro::confidence::Calibrator identity("identity");
    identity.apply(doc);
    auto* wrapper = new OcrproDocument();
    wrapper->doc = std::move(doc);
    return wrapper;
  } catch (const std::exception& e) {
    set_error(e.what());
    return nullptr;
  }
}

int ocrpro_document_redo(OcrproDocument* doc) {
  clear_error();
  if (!doc) {
    set_error("document is null");
    return 0;
  }
  try {
    return doc->doc.redo_last_action() ? 1 : 0;
  } catch (const std::exception& e) {
    set_error(e.what());
    return 0;
  }
}

int ocrpro_document_confirm_all_review(OcrproDocument* doc) {
  clear_error();
  if (!doc) {
    set_error("document is null");
    return 0;
  }
  try {
    return doc->doc.confirm_all_review_nodes();
  } catch (const std::exception& e) {
    set_error(e.what());
    return 0;
  }
}

char* ocrpro_pdf_extract_text(const char* pdf_path) {
  if (!pdf_path) return nullptr;
  try {
    const auto layer = ocrpro::pdf::extract_text_layer_from_file(pdf_path);
    if (!layer.ok) return nullptr;
    const std::string joined = layer.joined();
    char* out = static_cast<char*>(std::malloc(joined.size() + 1));
    if (!out) return nullptr;
    std::memcpy(out, joined.data(), joined.size());
    out[joined.size()] = '\0';
    return out;
  } catch (...) {
    return nullptr;
  }
}

OcrproFormulaRecognizer* ocrpro_formula_recognizer_create(const char* model_dir,
                                                          const char* provider_name,
                                                          int allow_cpu_fallback) {
  clear_error();
  if (!model_dir || !*model_dir) {
    set_error("model_dir is empty");
    return nullptr;
  }
  try {
    const std::string dir(model_dir);
    ocrpro::formula::FormulaRecognizerConfig config;
    config.image_resizer_path = dir + "/image_resizer.onnx";
    config.encoder_path = dir + "/encoder.onnx";
    config.decoder_path = dir + "/decoder.onnx";
    config.tokenizer_path = dir + "/tokenizer.json";
    config.provider = ocrpro::recognition::execution_provider_from_string(
        provider_name && *provider_name ? provider_name : "cpu");
    config.allow_cpu_fallback = allow_cpu_fallback != 0;
    std::string error;
    auto recognizer = ocrpro::formula::OnnxFormulaRecognizer::create(config, &error);
    if (!recognizer) {
      set_error(error);
      return nullptr;
    }
    auto* wrapper = new OcrproFormulaRecognizer();
    wrapper->recognizer = std::move(recognizer);
    return wrapper;
  } catch (const std::exception& e) {
    set_error(e.what());
    return nullptr;
  }
}

void ocrpro_formula_recognizer_destroy(OcrproFormulaRecognizer* recognizer) { delete recognizer; }

char* ocrpro_formula_recognize_rgb(const OcrproFormulaRecognizer* recognizer,
                                   const unsigned char* pixels, int width, int height,
                                   int channels, double* out_confidence) {
  clear_error();
  if (!recognizer || !recognizer->recognizer || !pixels || width <= 0 || height <= 0 ||
      (channels != 1 && channels != 3 && channels != 4)) {
    set_error("invalid formula arguments");
    return nullptr;
  }
  try {
    const size_t total = static_cast<size_t>(width) * static_cast<size_t>(height) *
                         static_cast<size_t>(channels);
    std::vector<uint8_t> bytes(pixels, pixels + total);
    const ocrpro::image::Image image =
        ocrpro::image::from_raw(width, height, channels, std::move(bytes));
    const auto result = recognizer->recognizer->recognize(image);
    if (!result.ok || result.latex.empty()) {
      set_error(result.error.empty() ? "formula not recognized" : result.error);
      return nullptr;
    }
    if (out_confidence) *out_confidence = result.confidence;
    return copy_string(result.latex);
  } catch (const std::exception& e) {
    set_error(e.what());
    return nullptr;
  } catch (...) {
    set_error("unknown formula recognition error");
    return nullptr;
  }
}

int ocrpro_document_apply_formulas(OcrproDocument* doc,
                                   const OcrproFormulaRecognizer* recognizer,
                                   const char* image_root, int* out_candidates,
                                   int* out_recognized, int* out_failed, int* out_no_image) {
  clear_error();
  if (!doc || !recognizer || !recognizer->recognizer) {
    set_error("invalid formula apply arguments");
    return 0;
  }
  try {
    const std::string root = image_root ? image_root : "";
    ocrpro::formula::FormulaCropFn crop = [&root](const ocrpro::odm::Page& page,
                                                  const ocrpro::odm::LayoutBlock& block) {
      const std::string& rel = page.original_image;
      if (rel.empty()) return ocrpro::image::Image{};
      std::vector<std::string> candidates;
      if (!root.empty()) {
        const char last = root.back();
        candidates.push_back((last == '/' || last == '\\') ? root + rel : root + "/" + rel);
      }
      candidates.push_back(rel);
      ocrpro::image::Image page_image;
      for (const auto& candidate : candidates) {
        try {
          page_image = ocrpro::image::load(candidate);
          break;
        } catch (...) {
        }
      }
      if (page_image.empty()) return ocrpro::image::Image{};
      const int margin = 4;
      int x0 = static_cast<int>(std::floor(block.bbox.x)) - margin;
      int y0 = static_cast<int>(std::floor(block.bbox.y)) - margin;
      int x1 = static_cast<int>(std::ceil(block.bbox.x + block.bbox.w)) + margin;
      int y1 = static_cast<int>(std::ceil(block.bbox.y + block.bbox.h)) + margin;
      x0 = std::max(0, std::min(x0, page_image.width));
      y0 = std::max(0, std::min(y0, page_image.height));
      x1 = std::max(0, std::min(x1, page_image.width));
      y1 = std::max(0, std::min(y1, page_image.height));
      if (x1 - x0 < 4 || y1 - y0 < 4) return ocrpro::image::Image{};
      return ocrpro::image::crop(page_image, x0, y0, x1 - x0, y1 - y0);
    };
    const auto counters =
        ocrpro::formula::apply_formula_recognizer(doc->doc, *recognizer->recognizer, crop);
    if (out_candidates) *out_candidates = counters.candidates;
    if (out_recognized) *out_recognized = counters.recognized;
    if (out_failed) *out_failed = counters.failed;
    if (out_no_image) *out_no_image = counters.no_image;
    return 1;
  } catch (const std::exception& e) {
    set_error(e.what());
    return 0;
  }
}

}  // extern "C"
