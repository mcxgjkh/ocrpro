// Small CLI over the shared C++ core: layout raw OCR output, inspect and export ODM.
#include <cmath>
#include <fstream>
#include <map>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "confidence/calibration.hpp"
#include "document/odm.hpp"
#include "exporter/docx/docx_exporter.hpp"
#include "exporter/pdf/pdf_exporter.hpp"
#include "formula/formula_recognizer.hpp"
#include "image/image.hpp"
#include "layout/layout_analyzer.hpp"
#include "pipeline/pipeline.hpp"
#include "pdf_text/pdf_text_extractor.hpp"
#include "recognition/onnx_recognition_engine.hpp"
#include "recognition/onnx_text_detector.hpp"

using namespace ocrpro;

namespace {

std::string read_text(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) throw std::runtime_error("cannot open " + path);
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

void write_text(const std::string& path, const std::string& content) {
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) throw std::runtime_error("cannot write " + path);
  out << content;
}

int usage() {
  std::cout << "usage:\n"
               "  ocrpro_cli info <doc.json>\n"
               "  ocrpro_cli layout <in.json> <out.json>\n"
               "  ocrpro_cli pdf-text <in.pdf>\n"
               "  ocrpro_cli formula <in.json> <out.json> --model-dir <dir> [--image-root dir] [--provider cpu|cuda|dml] [--threads n]\n"
               "  ocrpro_cli export <doc.json> <out.docx|out.pdf> [--preserve-layout] [--fidelity img...] [--font font.ttf]\n"
               "  ocrpro_cli recognize <out.json> --det <det.onnx> --rec <rec.onnx> [--model-id id] [--title t] [--calibration cal.json] <images...>\n";
  return 2;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) return usage();
  const std::string cmd = argv[1];
  try {
    if (cmd == "info" && argc >= 3) {
      const odm::Document doc = odm::Document::from_json(read_text(argv[2]));
      int nodes = 0, blocks = 0, reviews = 0;
      for (const auto& p : doc.pages) {
        nodes += static_cast<int>(p.nodes.size());
        blocks += static_cast<int>(p.blocks.size());
      }
      reviews = doc.confidence_info.review_count;
      std::cout << "title: " << doc.metadata.title << "\n"
                << "pages: " << doc.pages.size() << " nodes: " << nodes
                << " blocks: " << blocks << " reviews: " << reviews << "\n";
      return 0;
    }
    if (cmd == "rec-lines" && argc >= 4) {
      // Line-level recognition: each input image is treated as ONE text line, so
      // detection granularity cannot distort recognition evaluation (used by the
      // training/evaluation pipeline and the language eval sets).
      std::string rec_path, title, model_id, provider_name = "cpu";
      bool allow_cpu_fallback = true;
      std::vector<std::string> images;
      for (int i = 3; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--rec" && i + 1 < argc) rec_path = argv[++i];
        else if (arg == "--title" && i + 1 < argc) title = argv[++i];
        else if (arg == "--model-id" && i + 1 < argc) model_id = argv[++i];
        else if (arg == "--provider" && i + 1 < argc) provider_name = argv[++i];
        else if (arg == "--no-cpu-fallback") allow_cpu_fallback = false;
        else images.push_back(arg);
      }
      if (rec_path.empty() || images.empty()) return usage();
      bool recognized = true;
      const recognition::ExecutionProvider provider =
          recognition::execution_provider_from_string(provider_name, &recognized);
      if (!recognized) {
        std::cerr << "unknown provider: " << provider_name << "\n";
        return 2;
      }
      recognition::OnnxRecognitionConfig rec_config;
      rec_config.model_path = rec_path;
      rec_config.provider = provider;
      rec_config.allow_cpu_fallback = allow_cpu_fallback;
      if (!model_id.empty()) rec_config.model_id = model_id;
      std::string error;
      auto recognizer = recognition::OnnxRecognitionEngine::create(rec_config, &error);
      if (!recognizer) {
        std::cerr << "recognizer init failed: " << error << "\n";
        return 1;
      }
      odm::Document doc;
      doc.metadata.title = title.empty() ? "OCR Pro lines" : title;
      doc.metadata.created_at = "1970-01-01T00:00:00Z";
      doc.metadata.updated_at = doc.metadata.created_at;
      int page_index = 0;
      for (const auto& image_path : images) {
        const image::Image img = image::load(image_path);
        recognition::RecognitionRequest req;
        req.crop = img;
        req.bbox = {0.0, 0.0, static_cast<double>(img.width), static_cast<double>(img.height)};
        req.page_index = page_index;
        req.region_index = 0;
        const auto resp = recognizer->recognize(req);
        odm::Page page;
        page.index = page_index;
        page.original_image = image_path;
        page.width = img.width;
        page.height = img.height;
        page.coordinates.original_width = img.width;
        page.coordinates.original_height = img.height;
        page.coordinates.processed_width = img.width;
        page.coordinates.processed_height = img.height;
        page.coordinates.recompute_inverse();
        if (resp.ok()) {
          odm::TextNode node;
          node.original_text = resp.best()->text;
          node.text = resp.best()->text;
          node.confidence = resp.best()->confidence;
          node.calibrated_confidence = node.confidence;
          node.kind = resp.best()->kind;
          node.page_index = page_index;
          node.bbox = req.bbox;
          node.model_id = resp.model_id;
          node.backend = resp.backend;
          page.nodes.push_back(std::move(node));
        }
        doc.pages.push_back(std::move(page));
        ++page_index;
      }
      doc.engine_info.recognizer_id = recognizer->id();
      doc.engine_info.backend = recognizer->backend();
      doc.engine_info.provider = recognition::to_string(recognizer->active_provider());
      doc.engine_info.detector_id = "none (line-level recognition)";
      write_text(argv[2], doc.to_json(2));
      std::cout << "recognized " << doc.pages.size() << " line(s) with " << recognizer->backend()
                << "\n";
      return 0;
    }
    if (cmd == "backends") {
      for (const auto& probe : recognition::GpuBackendManager::probe_all()) {
        std::cout << recognition::to_string(probe.provider) << "\t"
                  << (probe.available ? "available" : "unavailable") << "\t" << probe.detail << "\n";
      }
      return 0;
    }
    if (cmd == "pdf-text" && argc >= 3) {
      const auto layer = pdf::extract_text_layer_from_file(argv[2]);
      if (!layer.ok) {
        std::cout << "no usable native text layer\n";
        return 1;
      }
      std::cout << "pages=" << layer.pages.size() << " chars=" << layer.char_count << "\n";
      std::cout << layer.joined() << "\n";
      return 0;
    }
    if (cmd == "formula" && argc >= 4) {
      // Fill ODM Formula blocks with LaTeX from a cropped region of the page image
      // (plan task 7). Blocks without a usable image are left untouched; failures are
      // marked unrecognized so the image evidence is kept (never invent a formula).
      const std::string doc_path = argv[2];
      const std::string out_path = argv[3];
      const odm::Document doc = odm::Document::from_json(read_text(doc_path));
      std::string model_dir, image_root, provider_name = "cpu";
      int threads = 0;
      bool allow_cpu_fallback = true;
      for (int i = 4; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--model-dir" && i + 1 < argc) model_dir = argv[++i];
        else if (arg == "--image-root" && i + 1 < argc) image_root = argv[++i];
        else if (arg == "--provider" && i + 1 < argc) provider_name = argv[++i];
        else if (arg == "--threads" && i + 1 < argc) threads = std::stoi(argv[++i]);
        else if (arg == "--no-cpu-fallback") allow_cpu_fallback = false;
      }
      if (model_dir.empty()) {
        std::cerr << "formula requires --model-dir <dir> (image_resizer/encoder/decoder/tokenizer)\n";
        return 2;
      }
      formula::FormulaRecognizerConfig config;
      config.image_resizer_path = model_dir + "/image_resizer.onnx";
      config.encoder_path = model_dir + "/encoder.onnx";
      config.decoder_path = model_dir + "/decoder.onnx";
      config.tokenizer_path = model_dir + "/tokenizer.json";
      config.threads = threads;
      config.provider = recognition::execution_provider_from_string(provider_name);
      config.allow_cpu_fallback = allow_cpu_fallback;
      std::string create_error;
      auto recognizer = formula::OnnxFormulaRecognizer::create(config, &create_error);
      if (!recognizer) {
        std::cerr << "formula recognizer init failed: " << create_error << "\n";
        return 1;
      }
      std::string doc_dir;
      const auto slash = doc_path.find_last_of("/\\");
      if (slash != std::string::npos) doc_dir = doc_path.substr(0, slash + 1);

      auto load_page = [&](const std::string& rel) -> image::Image {
        if (rel.empty()) return {};
        std::vector<std::string> candidates;
        if (!image_root.empty()) candidates.push_back(image_root + "/" + rel);
        candidates.push_back(rel);
        if (!doc_dir.empty()) candidates.push_back(doc_dir + rel);
        for (const auto& candidate : candidates) {
          try {
            return image::load(candidate);
          } catch (...) {
          }
        }
        return {};
      };
      formula::FormulaCropFn crop = [&](const odm::Page& page, const odm::LayoutBlock& block) {
        const image::Image page_image = load_page(page.original_image);
        if (page_image.empty()) return image::Image{};
        const int margin = 4;
        int x0 = static_cast<int>(std::floor(block.bbox.x)) - margin;
        int y0 = static_cast<int>(std::floor(block.bbox.y)) - margin;
        int x1 = static_cast<int>(std::ceil(block.bbox.x + block.bbox.w)) + margin;
        int y1 = static_cast<int>(std::ceil(block.bbox.y + block.bbox.h)) + margin;
        x0 = std::max(0, std::min(x0, page_image.width));
        y0 = std::max(0, std::min(y0, page_image.height));
        x1 = std::max(0, std::min(x1, page_image.width));
        y1 = std::max(0, std::min(y1, page_image.height));
        if (x1 - x0 < 4 || y1 - y0 < 4) return image::Image{};
        return image::crop(page_image, x0, y0, x1 - x0, y1 - y0);
      };
      odm::Document out_doc = doc;
      const formula::FormulaApplyCounters counters =
          formula::apply_formula_recognizer(out_doc, *recognizer, crop);
      write_text(out_path, out_doc.to_json(2));
      std::cout << "candidates=" << counters.candidates << " recognized=" << counters.recognized
                << " failed=" << counters.failed << " no_image=" << counters.no_image << "\n";
      return 0;
    }
    if (cmd == "layout" && argc >= 4) {
      odm::Document doc = odm::Document::from_json(read_text(argv[2]));
      for (auto& page : doc.pages) {
        if (page.blocks.empty()) {
          layout::apply_layout(page);
        }
      }
      confidence::Calibrator identity("identity");
      identity.apply(doc);
      write_text(argv[3], doc.to_json(2));
      std::cout << "laid out " << doc.pages.size() << " page(s); reviews="
                << doc.confidence_info.review_count << "\n";
      return 0;
    }
    if (cmd == "recognize" && argc >= 5) {
      const std::string out_path = argv[2];
      std::string det_path, rec_path, title, calibration_path, model_id, provider_name = "cpu";
      std::string rec_zh_path, rec_en_path, rec_mixed_path;
      int rec_batch_size = 1;
      int page_threads = 1;
      int infer_threads = 0;
      std::string layout_path;
      double layout_threshold = 0.35;
      bool allow_cpu_fallback = true;
      int det_max_side = 2048;
      bool det_low_memory = true;
      double det_thresh = 0.3, det_box_thresh = 0.5, det_box_expand = 0.28;
      int ort_log_level = -1;
      std::string ort_profile_prefix;
      std::vector<std::string> images;
      for (int i = 3; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--det" && i + 1 < argc) det_path = argv[++i];
        else if (arg == "--rec" && i + 1 < argc) rec_path = argv[++i];
        else if (arg == "--title" && i + 1 < argc) title = argv[++i];
        else if (arg == "--calibration" && i + 1 < argc) calibration_path = argv[++i];
        else if (arg == "--model-id" && i + 1 < argc) model_id = argv[++i];
        else if (arg == "--provider" && i + 1 < argc) provider_name = argv[++i];
        else if (arg == "--batch-size" && i + 1 < argc) rec_batch_size = std::stoi(argv[++i]);
        else if (arg == "--page-threads" && i + 1 < argc) page_threads = std::stoi(argv[++i]);
        else if (arg == "--threads" && i + 1 < argc) infer_threads = std::stoi(argv[++i]);
        else if (arg == "--ort-log-level" && i + 1 < argc) ort_log_level = std::stoi(argv[++i]);
        else if (arg == "--ort-profile" && i + 1 < argc) ort_profile_prefix = argv[++i];
        else if (arg == "--layout" && i + 1 < argc) layout_path = argv[++i];
        else if (arg == "--layout-threshold" && i + 1 < argc) layout_threshold = std::stod(argv[++i]);
        else if (arg == "--rec-zh" && i + 1 < argc) rec_zh_path = argv[++i];
        else if (arg == "--rec-en" && i + 1 < argc) rec_en_path = argv[++i];
        else if (arg == "--rec-mixed" && i + 1 < argc) rec_mixed_path = argv[++i];
        else if (arg == "--no-cpu-fallback") allow_cpu_fallback = false;
        else if (arg == "--det-max-side" && i + 1 < argc) det_max_side = std::stoi(argv[++i]);
        else if (arg == "--det-low-memory" && i + 1 < argc) det_low_memory = std::stoi(argv[++i]) != 0;
        else if (arg == "--det-thresh" && i + 1 < argc) det_thresh = std::stod(argv[++i]);
        else if (arg == "--det-box-thresh" && i + 1 < argc) det_box_thresh = std::stod(argv[++i]);
        else if (arg == "--det-box-expand" && i + 1 < argc) det_box_expand = std::stod(argv[++i]);
        else images.push_back(arg);
      }
      if (det_path.empty() || rec_path.empty() || images.empty()) return usage();
      std::string error;
      bool provider_recognized = true;
      const recognition::ExecutionProvider provider =
          recognition::execution_provider_from_string(provider_name, &provider_recognized);
      if (!provider_recognized) {
        std::cerr << "unknown provider: " << provider_name << "\n";
        return 2;
      }
      recognition::OnnxDetectorConfig det_config;
      det_config.model_path = det_path;
      det_config.provider = provider;
      det_config.allow_cpu_fallback = allow_cpu_fallback;
      det_config.max_side_len = det_max_side;
      det_config.low_memory = det_low_memory;
      det_config.thresh = det_thresh;
      det_config.box_thresh = det_box_thresh;
      det_config.box_expand = det_box_expand;
      det_config.intra_op_threads = infer_threads;
      det_config.log_severity_level = ort_log_level;
      det_config.profile_prefix = ort_profile_prefix;
      auto detector = recognition::OnnxTextDetector::create(det_config, &error);
      if (!detector) {
        std::cerr << "detector init failed: " << error << "\n";
        return 1;
      }
      recognition::OnnxRecognitionConfig rec_config;
      rec_config.model_path = rec_path;
      rec_config.provider = provider;
      rec_config.allow_cpu_fallback = allow_cpu_fallback;
      rec_config.intra_op_threads = infer_threads;
      rec_config.log_severity_level = ort_log_level;
      rec_config.profile_prefix = ort_profile_prefix;
      if (!model_id.empty()) rec_config.model_id = model_id;
      auto recognizer = recognition::OnnxRecognitionEngine::create(rec_config, &error);
      if (!recognizer) {
        std::cerr << "recognizer init failed: " << error << "\n";
        return 1;
      }
      std::shared_ptr<layout::OnnxLayoutDetector> layout_detector;
      if (!layout_path.empty()) {
        layout::OnnxLayoutConfig layout_config;
        layout_config.model_path = layout_path;
        layout_config.provider = provider;
        layout_config.allow_cpu_fallback = allow_cpu_fallback;
        layout_config.score_threshold = layout_threshold;
        std::string layout_error;
        layout_detector = layout::OnnxLayoutDetector::create(layout_config, &layout_error);
        if (!layout_detector) {
          std::cerr << "layout model init failed: " << layout_error << "\n";
          return 1;
        }
      }
      pipeline::PipelineConfig pipeline_config;
      pipeline_config.layout_detector = layout_detector;
      pipeline_config.recognition_batch_size = std::max(1, rec_batch_size);
      pipeline_config.calibrator = confidence::Calibrator("identity");
      if (!calibration_path.empty()) {
        pipeline_config.calibrator =
            confidence::Calibrator::from_json(read_text(calibration_path));
        if (pipeline_config.calibrator.has_thresholds()) {
          pipeline_config.thresholds = pipeline_config.calibrator.thresholds();
        }
      }
      // Optional language-specialized recognizers (plan 3.4). The router only uses an
      // entry when the recognized script supports it; disagreement lowers confidence.
      std::map<std::string, std::shared_ptr<recognition::IRecognitionEngine>> language_models;
      auto add_language_model = [&](const std::string& lang, const std::string& path) {
        if (path.empty()) return;
        recognition::OnnxRecognitionConfig cfg;
        cfg.model_path = path;
        cfg.provider = provider;
        cfg.allow_cpu_fallback = allow_cpu_fallback;
        cfg.model_id = model_id.empty() ? ("ppocr-" + lang + "-onnx-rec") : (model_id + "-" + lang);
        std::string lang_error;
        auto engine = recognition::OnnxRecognitionEngine::create(cfg, &lang_error);
        if (!engine) {
          std::cerr << "language model " << lang << " init failed: " << lang_error << "\n";
          return;
        }
        language_models[lang] =
            std::shared_ptr<recognition::IRecognitionEngine>(std::move(engine));
      };
      add_language_model("zh", rec_zh_path);
      add_language_model("en", rec_en_path);
      add_language_model("mixed", rec_mixed_path);

      const std::string rec_backend = recognizer->backend();
      const std::string det_provider = recognition::to_string(detector->active_provider());
      const std::string det_fallback = detector->provider_fallback_reason();
      if (!det_fallback.empty()) std::cerr << "warning: " << det_fallback << "\n";
      pipeline::ModelBinding models;
      models.primary = std::shared_ptr<recognition::IRecognitionEngine>(std::move(recognizer));
      models.language_models = language_models;
      std::shared_ptr<detection::ITextDetector> shared_detector(std::move(detector));
      pipeline::OcrPipeline pipeline(pipeline_config, models, shared_detector);
      std::cout << "detector=" << pipeline.detector_id() << " provider=" << det_provider
                << " recognizer_backend=" << rec_backend
                << " layout=" << (layout_detector ? layout_detector->id() : "geometric") << "\n";
      odm::Document doc;
      doc.metadata.title = title.empty() ? "OCR Pro note" : title;
      doc.metadata.created_at = "1970-01-01T00:00:00Z";
      doc.metadata.updated_at = doc.metadata.created_at;
      doc.metadata.source_name = images.front();
      if (page_threads > 1 && images.size() > 1) {
        std::vector<pipeline::PipelineStats> stats_per_page;
        doc.pages = pipeline::process_pages(pipeline, images, page_threads, &stats_per_page);
        for (size_t i = 0; i < doc.pages.size(); ++i) {
          std::cout << "page " << i << ": regions=" << stats_per_page[i].regions
                    << " nodes=" << doc.pages[i].nodes.size() << "\n";
        }
      } else {
        int page_index = 0;
        for (const auto& image_path : images) {
          const image::Image img = image::load(image_path);
          pipeline::PipelineStats stats;
          doc.pages.push_back(pipeline.process_page(img, page_index, image_path, "", &stats));
          std::cout << "page " << page_index << ": regions=" << stats.regions
                    << " nodes=" << doc.pages.back().nodes.size() << "\n";
          ++page_index;
        }
      }
      pipeline.fill_engine_info(doc);
      doc.engine_info.fallback_reason = det_fallback;
      pipeline_config.calibrator.apply(doc, pipeline_config.thresholds);
      write_text(out_path, doc.to_json(2));
      int nodes = 0;
      for (const auto& p : doc.pages) nodes += static_cast<int>(p.nodes.size());
      std::cout << "wrote " << doc.pages.size() << " page(s), " << nodes
                << " nodes to " << out_path << "\n";
      return 0;
    }
    if (cmd == "export" && argc >= 4) {
      const odm::Document doc = odm::Document::from_json(read_text(argv[2]));
      const std::string out_path = argv[3];
      bool preserve_layout = false;
      bool fidelity = false;
      std::string font_path;
      std::string image_root;
      std::vector<std::string> images;
      for (int i = 4; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--preserve-layout") preserve_layout = true;
        else if (arg == "--fidelity") fidelity = true;
        else if (arg == "--font" && i + 1 < argc) font_path = argv[++i];
        else if (arg == "--image-root" && i + 1 < argc) image_root = argv[++i];
        else images.push_back(arg);
      }
      if (out_path.size() >= 5 && out_path.substr(out_path.size() - 5) == ".docx") {
        exporter::DocxExportOptions options;
        options.preserve_layout = preserve_layout;
        options.image_root = image_root;
        const auto res = exporter::export_docx(doc, out_path, options);
        if (!res.ok) {
          std::cerr << "export failed: " << res.error << "\n";
          return 1;
        }
        std::cout << "wrote " << res.bytes_written << " bytes to " << out_path << "\n";
        return 0;
      }
      exporter::PdfExportOptions options;
      options.fidelity = fidelity;
      options.image_root = image_root;
      options.font_path = font_path.empty() ? doc.export_settings.pdf_font_path : font_path;
      if (fidelity) {
        for (const auto& path : images) options.page_images.push_back(image::load(path));
      }
      const auto res = exporter::export_pdf(doc, out_path, options);
      if (!res.ok) {
        std::cerr << "export failed: " << res.error << "\n";
        return 1;
      }
      std::cout << "wrote " << res.bytes_written << " bytes to " << out_path << "\n";
      return 0;
    }
    return usage();
  } catch (const std::exception& e) {
    std::cerr << "error: " << e.what() << "\n";
    return 1;
  }
}
