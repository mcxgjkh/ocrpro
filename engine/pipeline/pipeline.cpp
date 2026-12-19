#include "pipeline/pipeline.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <exception>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>

#include "core/time_utils.hpp"
#include "layout/neural_layout.hpp"

namespace ocrpro::pipeline {

namespace {

Affine invert_affine(const Affine& m) {
  const double det = m.a * m.d - m.b * m.c;
  if (std::abs(det) < 1e-12) return Affine{};
  Affine inv;
  inv.a = m.d / det;
  inv.b = -m.b / det;
  inv.c = -m.c / det;
  inv.d = m.a / det;
  inv.e = (m.c * m.f - m.d * m.e) / det;
  inv.f = (m.b * m.e - m.a * m.f) / det;
  return inv;
}

TextKind infer_kind(const std::string& text, TextKind fallback) {
  if (fallback != TextKind::Other) return fallback;
  bool has_cjk = false;
  bool has_latin = false;
  bool has_digit = false;
  for (size_t i = 0; i < text.size();) {
    const unsigned char c = static_cast<unsigned char>(text[i]);
    if (c < 0x80) {
      if (std::isalpha(c)) has_latin = true;
      else if (std::isdigit(c)) has_digit = true;
      ++i;
    } else {
      // Crude UTF-8 CJK range check (3-byte sequences starting E4..E9).
      if (i + 2 < text.size() && c >= 0xE4 && c <= 0xE9) has_cjk = true;
      i += (c >= 0xF0) ? 4 : (c >= 0xE0) ? 3 : 2;
    }
  }
  if (has_cjk && (has_latin || has_digit)) return TextKind::Mixed;
  if (has_cjk) return TextKind::Chinese;
  if (has_latin) return TextKind::English;
  if (has_digit) return TextKind::Number;
  return TextKind::Other;
}

detection::DetectResult detect_regions(
    const image::Image& processed, const detection::ITextDetector& detector,
    const detection::TextDetectorOptions& opts, const PipelineConfig& config) {
  const int max_side = std::max(processed.width, processed.height);
  if (!config.enable_tiling || max_side <= config.max_tile_side) {
    return detector.detect_checked(processed, opts);
  }
  const auto tiles = image::plan_tiles(processed.width, processed.height, config.max_tile_side,
                                       config.tile_overlap);
  std::vector<std::vector<image::ScoredBox>> tile_boxes(tiles.size());
  for (size_t i = 0; i < tiles.size(); ++i) {
    const auto& t = tiles[i];
    const int x = static_cast<int>(t.rect.x);
    const int y = static_cast<int>(t.rect.y);
    const int w = static_cast<int>(t.rect.w);
    const int h = static_cast<int>(t.rect.h);
    const image::Image crop = image::crop(processed, x, y, w, h);
    const auto tile_result = detector.detect_checked(crop, opts);
    if (!tile_result.error.empty()) {
      detection::DetectResult failed;
      failed.error = tile_result.error;
      return failed;
    }
    const auto& regions = tile_result.regions;
    tile_boxes[i].reserve(regions.size());
    for (const auto& r : regions) {
      // Tile-local coordinates; merge_tile_boxes shifts them back to page space.
      tile_boxes[i].push_back({r.rect, r.score});
    }
  }
  const auto merged = image::merge_tile_boxes(tiles, tile_boxes);
  detection::DetectResult result;
  result.regions.reserve(merged.size());
  for (const auto& r : merged) {
    detection::DetectedRegion d;
    d.rect = r;
    d.score = 1.0;
    d.quad = detection::rect_to_quad(r);
    result.regions.push_back(std::move(d));
  }
  return result;
}

}  // namespace

OcrPipeline::OcrPipeline(PipelineConfig config, ModelBinding models,
                         std::shared_ptr<detection::ITextDetector> detector)
    : config_(std::move(config)), models_(std::move(models)) {
  if (!models_.primary) {
    throw std::invalid_argument("OcrPipeline requires a primary recognition engine");
  }
  if (detector) {
    detector_ = std::move(detector);
  } else if (config_.allow_classical_detector) {
    detector_ = std::make_shared<detection::ClassicalTextDetector>();
  } else {
    throw std::invalid_argument(
        "OcrPipeline requires a neural text detector; the classical detector is only "
        "available with PipelineConfig::allow_classical_detector = true");
  }
}

std::string OcrPipeline::detector_id() const { return detector_ ? detector_->id() : "none"; }

void OcrPipeline::fill_engine_info(odm::Document& doc) const {
  doc.engine_info.detector_id = detector_id();
  doc.engine_info.recognizer_id = models_.primary ? models_.primary->id() : "";
  doc.engine_info.backend = models_.primary ? models_.primary->backend() : "";
  // The provider suffix is part of the backend string for ONNX engines
  // ("onnxruntime:<provider>"); keep it in the dedicated field as well.
  const std::string& backend = doc.engine_info.backend;
  const size_t colon = backend.rfind(':');
  doc.engine_info.provider = colon == std::string::npos ? backend : backend.substr(colon + 1);
}

odm::Page OcrPipeline::process_page(const image::Image& original, int page_index,
                                    const std::string& original_image,
                                    const std::string& processed_image,
                                    PipelineStats* stats) const {
  if (original.empty()) throw std::invalid_argument("process_page: empty image");
  if (stats) *stats = {};

  const image::PreprocessResult pre = image::preprocess(original, config_.preprocess);
  if (pre.image.empty()) throw std::runtime_error("preprocessing produced an empty image");

  odm::Page page;
  page.index = page_index;
  page.original_image = original_image;
  page.processed_image = processed_image;
  page.width = original.width;
  page.height = original.height;
  page.coordinates.original_to_processed = pre.original_to_processed;
  page.coordinates.processed_to_original = invert_affine(pre.original_to_processed);
  page.coordinates.original_width = original.width;
  page.coordinates.original_height = original.height;
  page.coordinates.processed_width = pre.image.width;
  page.coordinates.processed_height = pre.image.height;

  const detection::DetectResult det_result =
      detect_regions(pre.image, *detector_, config_.detector, config_);
  if (!det_result.error.empty()) {
    throw std::runtime_error("text detection failed: " + det_result.error);
  }
  const auto& regions = det_result.regions;

  // Phase 1: build every region request and run the primary engine (batched when the
  // backend supports it, which is what makes GPU/CPU throughput scale).
  struct RegionWork {
    recognition::RecognitionRequest request;
    detection::DetectedRegion region;
    int region_index = 0;
  };
  std::vector<RegionWork> works;
  works.reserve(regions.size());
  int next_index = 0;
  for (const auto& region : regions) {
    const int rx = std::max(0, static_cast<int>(std::floor(region.rect.x)));
    const int ry = std::max(0, static_cast<int>(std::floor(region.rect.y)));
    const int rw = std::min(pre.image.width - rx, std::max(1, static_cast<int>(std::ceil(region.rect.w))));
    const int rh = std::min(pre.image.height - ry, std::max(1, static_cast<int>(std::ceil(region.rect.h))));
    if (rw <= 0 || rh <= 0) continue;
    RegionWork work;
    work.region = region;
    work.region_index = next_index++;
    work.request.crop = image::crop(pre.image, rx, ry, rw, rh);
    work.request.bbox = {static_cast<double>(rx), static_cast<double>(ry),
                         static_cast<double>(rw), static_cast<double>(rh)};
    work.request.page_index = page_index;
    work.request.region_index = work.region_index;
    work.request.language_hint = config_.language_hint;
    works.push_back(std::move(work));
  }

  std::vector<recognition::RecognitionResponse> primary_responses;
  const int batch_size = std::max(1, config_.recognition_batch_size);
  if (batch_size > 1 && models_.primary->supports_batch() && works.size() > 1) {
    for (size_t start = 0; start < works.size(); start += static_cast<size_t>(batch_size)) {
      std::vector<recognition::RecognitionRequest> chunk;
      const size_t end = std::min(works.size(), start + static_cast<size_t>(batch_size));
      for (size_t i = start; i < end; ++i) chunk.push_back(works[i].request);
      auto chunk_responses = models_.primary->recognize_batch(chunk);
      chunk_responses.resize(chunk.size());
      if (stats) stats->primary_calls += static_cast<int>(chunk.size());
      for (auto& response : chunk_responses) {
        if (stats && !response.ok()) ++stats->primary_failures;
        primary_responses.push_back(std::move(response));
      }
    }
  } else {
    primary_responses.reserve(works.size());
    for (const auto& work : works) {
      if (stats) ++stats->primary_calls;
      auto response = models_.primary->recognize(work.request);
      if (stats && !response.ok()) ++stats->primary_failures;
      primary_responses.push_back(std::move(response));
    }
  }

  // Phase 2: cascade, language routing and node construction per region.
  std::string first_recognition_error;
  for (const auto& response : primary_responses) {
    if (!response.ok() && !response.error.empty() && first_recognition_error.empty()) {
      first_recognition_error = response.error;
    }
  }
  int region_index = 0;
  for (size_t wi = 0; wi < works.size(); ++wi) {
    const RegionWork& work = works[wi];
    const recognition::RecognitionRequest& req = work.request;
    const detection::DetectedRegion& region = work.region;
    region_index = work.region_index;
    recognition::RecognitionResponse primary = primary_responses[wi];

    recognition::RecognitionResponse chosen = primary;
    if (models_.secondary) {
      const double primary_conf = primary.ok() ? primary.best()->confidence : -1.0;
      if (!primary.ok() || primary_conf < config_.cascade_trigger_confidence) {
        if (stats) ++stats->cascade_calls;
        const auto secondary = models_.secondary->recognize(req);
        if (secondary.ok() &&
            (!primary.ok() || secondary.best()->confidence > primary.best()->confidence)) {
          chosen = secondary;
        }
      }
    }
    if (!chosen.ok()) {
      ++region_index;  // keep fixture alignment even when a region fails
      continue;
    }

    // Language routing (plan 3.4): decide the script from the recognized text and,
    // when a specialized model is bound for it, ask that model as well. Disagreement
    // lowers confidence instead of silently picking a winner; the original image
    // region is always kept through the node bbox/quad.
    double disagreement_penalty = 1.0;
    if (config_.enable_language_routing && !models_.language_models.empty()) {
      const auto* current = chosen.best();
      const language::RouteDecision route =
          language::route_text(current->text, config_.language_hint);
      auto it = models_.language_models.find(route.language);
      if (route.confident && it != models_.language_models.end() && it->second &&
          it->second->id() != chosen.model_id) {
        if (stats) ++stats->language_routed;
        const auto specialized = it->second->recognize(req);
        if (specialized.ok()) {
          const auto* alt = specialized.best();
          if (language::texts_disagree(alt->text, current->text)) {
            if (stats) ++stats->language_disagreements;
            disagreement_penalty = language::disagreement_factor();
          }
          if (alt->confidence > current->confidence) chosen = specialized;
        }
      }
    }

    const auto* best = chosen.best();
    odm::TextNode node;
    node.original_text = best->text;
    node.text = best->text;
    node.confidence =
        std::min(1.0, std::max(0.0, best->confidence * disagreement_penalty));
    node.calibrated_confidence = node.confidence;
    node.kind = infer_kind(best->text, best->kind);
    node.page_index = page_index;
    // Map the processed-image box back to original image coordinates.
    node.bbox = page.coordinates.processed_to_original.apply(region.rect);
    for (const auto& corner : region.quad) {
      node.quad.push_back(page.coordinates.processed_to_original.apply(corner));
    }
    node.model_id = chosen.model_id.empty() ? models_.primary->id() : chosen.model_id;
    node.backend = chosen.backend.empty() ? models_.primary->backend() : chosen.backend;
    page.nodes.push_back(std::move(node));
    ++region_index;
  }
  if (stats) stats->regions = static_cast<int>(works.size());
  if (page.nodes.empty() && !works.empty() && !first_recognition_error.empty()) {
    // Every region failed at runtime: surface the error instead of emitting an empty,
    // apparently successful page (a provider failure must not look like "no text").
    throw std::runtime_error("text recognition failed: " + first_recognition_error);
  }

  for (auto& node : page.nodes) {
    node.calibrated_confidence =
        config_.calibrator.calibrate(node.confidence, node.model_id, to_string(node.kind));
    node.confidence_level = confidence::level_for(node.calibrated_confidence, config_.thresholds);
    node.needs_review = !node.confirmed && confidence::is_review_level(node.confidence_level);
  }

  if (config_.layout_detector) {
    // Neural layout understanding (plan 4.1); geometry only fills the gaps.
    const auto regions = config_.layout_detector->detect(original);
    if (!regions.empty()) {
      layout::apply_neural_layout(page, regions);
    } else if (config_.run_layout) {
      layout::apply_layout(page, config_.layout);
    }
  } else if (config_.run_layout) {
    layout::apply_layout(page, config_.layout);
  } else {
    for (size_t i = 0; i < page.nodes.size(); ++i) {
      if (page.nodes[i].id.empty()) {
        page.nodes[i].id = "p" + std::to_string(page_index) + "_n" + std::to_string(i + 1);
      }
      page.nodes[i].page_index = page_index;
    }
  }
  return page;
}

std::vector<odm::Page> process_pages(const OcrPipeline& pipeline,
                                     const std::vector<std::string>& image_paths, int threads,
                                     std::vector<PipelineStats>* stats_per_page) {
  std::vector<odm::Page> pages(image_paths.size());
  std::vector<PipelineStats> all_stats(image_paths.size());
  if (image_paths.empty()) {
    if (stats_per_page) stats_per_page->clear();
    return pages;
  }
  const int workers = std::max(1, std::min(threads, static_cast<int>(image_paths.size())));

  std::atomic<size_t> next{0};
  std::mutex error_mutex;
  std::exception_ptr first_error;
  auto worker = [&]() {
    for (;;) {
      const size_t index = next.fetch_add(1);
      if (index >= image_paths.size()) return;
      try {
        const image::Image img = image::load(image_paths[index]);
        PipelineStats stats;
        pages[index] = pipeline.process_page(img, static_cast<int>(index), image_paths[index], "",
                                             &stats);
        all_stats[index] = stats;
      } catch (...) {
        std::lock_guard<std::mutex> lock(error_mutex);
        if (!first_error) first_error = std::current_exception();
        return;
      }
    }
  };

  if (workers == 1) {
    worker();
  } else {
    std::vector<std::thread> pool;
    pool.reserve(static_cast<size_t>(workers));
    for (int i = 0; i < workers; ++i) pool.emplace_back(worker);
    for (auto& t : pool) t.join();
  }
  if (first_error) std::rethrow_exception(first_error);
  if (stats_per_page) *stats_per_page = std::move(all_stats);
  return pages;
}

odm::Document OcrPipeline::process_image(const image::Image& original, const std::string& title,
                                         const std::string& original_image,
                                         const std::string& processed_image,
                                         PipelineStats* stats) const {
  odm::Document doc;
  doc.metadata.title = title;
  doc.metadata.created_at = now_iso8601();
  doc.metadata.updated_at = doc.metadata.created_at;
  doc.metadata.source_type = "image";
  doc.metadata.source_name = original_image;
  doc.pages.push_back(process_page(original, 0, original_image, processed_image, stats));
  fill_engine_info(doc);
  config_.calibrator.apply(doc, config_.thresholds);
  return doc;
}

}  // namespace ocrpro::pipeline
