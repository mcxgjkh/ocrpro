#include "language/language_router.hpp"
#include "pipeline/pipeline.hpp"
#include "core/errors.hpp"

#include <cmath>
#include <cstdio>
#include <stdexcept>

#include "test_framework.hpp"
#include "test_paths.hpp"

using namespace ocrpro;
using namespace ocrpro::image;
using namespace ocrpro::odm;
using namespace ocrpro::recognition;
using namespace ocrpro::pipeline;

namespace {

class SequenceBackend : public IRecognitionEngine {
 public:
  struct Spec {
    std::string text;
    double confidence = 0.9;
    TextKind kind = TextKind::Other;
    bool fail = false;
  };

  SequenceBackend(std::string id, std::vector<Spec> specs, int* call_counter = nullptr)
      : id_(std::move(id)), specs_(std::move(specs)), call_counter_(call_counter) {}

  std::string id() const override { return id_; }
  std::string backend() const override { return "sequence-test"; }
  bool available() const override { return true; }

  RecognitionResponse recognize(const RecognitionRequest& req) const override {
    if (call_counter_) ++(*call_counter_);
    RecognitionResponse resp;
    resp.model_id = id_;
    resp.backend = backend();
    if (req.region_index < 0 || req.region_index >= static_cast<int>(specs_.size())) {
      resp.error = "no spec";
      return resp;
    }
    const auto& s = specs_[static_cast<size_t>(req.region_index)];
    if (s.fail) {
      resp.error = "simulated failure";
      return resp;
    }
    RecognitionCandidate c;
    c.text = s.text;
    c.confidence = s.confidence;
    c.kind = s.kind;
    c.model_id = id_;
    resp.candidates.push_back(c);
    return resp;
  }

 private:
  std::string id_;
  std::vector<Spec> specs_;
  int* call_counter_;
};

Image make_lines(int w, int h, int lines, double first_line_fraction = 1.0) {
  Image img(w, h, 1, 235);
  const int margin = 20;
  const int spacing = (h - 2 * margin) / lines;
  for (int i = 0; i < lines; ++i) {
    const int y = margin + i * spacing + spacing / 4;
    const int right = (i == 0)
                          ? margin + static_cast<int>((w - 2 * margin) * first_line_fraction)
                          : w - margin;
    for (int dy = 0; dy < 10; ++dy) {
      for (int x = margin; x < right; ++x) {
        if ((x % 14) < 10) img.pixel(x, y + dy)[0] = 25;
      }
    }
  }
  return img;
}

}  // namespace

OCRPRO_TEST(pipeline_end_to_end_builds_odm) {
  auto primary = std::make_shared<SequenceBackend>("primary-v1", std::vector<SequenceBackend::Spec>{
      {"一、牛顿运动定律", 0.96, TextKind::Chinese},
      {"物体在不受外力作用时保持静止。", 0.93, TextKind::Chinese},
      {"F = ma", 0.40, TextKind::Formula},
      {"→ 质量越大，加速度越小", 0.30, TextKind::Chinese},
  });
  PipelineConfig config;
  config.allow_classical_detector = true;  // unit test uses the deterministic baseline detector
  config.calibrator = confidence::Calibrator("identity-test");
  Document doc = OcrPipeline(config, {primary, nullptr})
                     .process_image(make_lines(420, 300, 4, 0.55), "物理笔记", "page0.png",
                                    "page0_proc.png");

  CHECK_EQ(doc.metadata.title, std::string("物理笔记"));
  REQUIRE(doc.pages.size() == 1);
  const Page& page = doc.pages[0];
  CHECK_EQ(page.nodes.size(), static_cast<size_t>(4));
  CHECK_EQ(page.coordinates.original_width, 420);
  CHECK_EQ(page.coordinates.processed_width, 420);

  // Heading recognized by layout.
  CHECK(page.blocks.size() >= 3);
  CHECK(page.blocks.front().type == odm::BlockType::Heading);
  // Formula line got a formula block somewhere.
  bool has_formula = false;
  for (const auto& b : page.blocks) {
    if (b.type == odm::BlockType::Formula) has_formula = true;
  }
  CHECK(has_formula);

  // Confidence calibration & review flags.
  CHECK(doc.confidence_info.calibrated);
  CHECK_EQ(doc.confidence_info.calibrator_id, std::string("identity-test"));
  CHECK(doc.pages[0].nodes[0].confidence_level == ConfidenceLevel::High);
  CHECK(!doc.pages[0].nodes[0].needs_review);
  CHECK(doc.pages[0].nodes[2].needs_review);
  CHECK(doc.pages[0].nodes[3].confidence_level == ConfidenceLevel::VeryLow);
  CHECK(doc.pages[0].nodes[3].needs_review);

  // Every node has coordinates inside the original image.
  for (const auto& n : page.nodes) {
    CHECK(n.bbox.x >= -2 && n.bbox.y >= -2);
    CHECK(n.bbox.right() <= 422 && n.bbox.bottom() <= 302);
    CHECK(!n.id.empty());
    CHECK(!n.model_id.empty());
  }
}

OCRPRO_TEST(pipeline_cascade_and_fallback) {
  int primary_calls = 0;
  int secondary_calls = 0;
  auto primary = std::make_shared<SequenceBackend>(
      "primary-v1",
      std::vector<SequenceBackend::Spec>{
          {"低置信度结果", 0.30, TextKind::Chinese},
          {"高置信度结果", 0.95, TextKind::Chinese},
      },
      &primary_calls);
  auto secondary = std::make_shared<SequenceBackend>(
      "secondary-pro", std::vector<SequenceBackend::Spec>{
                           {"二次复核结果", 0.92, TextKind::Chinese},
                           {"不该被采用", 0.99, TextKind::Chinese},
                       },
      &secondary_calls);
  PipelineConfig config;
  config.allow_classical_detector = true;
  config.cascade_trigger_confidence = 0.80;
  PipelineStats stats;
  OcrPipeline pipe(config, {primary, secondary});
  Document doc = pipe.process_image(make_lines(300, 140, 2), "cascade", "", "", &stats);

  REQUIRE(doc.pages.size() == 1);
  REQUIRE(doc.pages[0].nodes.size() == static_cast<size_t>(2));
  CHECK_EQ(stats.primary_calls, 2);
  CHECK_EQ(stats.cascade_calls, 1);
  CHECK_EQ(secondary_calls, 1);
  // Region 0 came from secondary, region 1 from primary.
  bool found_secondary = false;
  bool found_primary = false;
  for (const auto& n : doc.pages[0].nodes) {
    if (n.text == "二次复核结果") {
      found_secondary = true;
      CHECK_EQ(n.model_id, std::string("secondary-pro"));
    }
    if (n.text == "高置信度结果") {
      found_primary = true;
      CHECK_EQ(n.model_id, std::string("primary-v1"));
    }
  }
  CHECK(found_secondary);
  CHECK(found_primary);

  // Primary failure falls back to secondary.
  auto failing = std::make_shared<SequenceBackend>("broken", std::vector<SequenceBackend::Spec>{
                                                                  {"", 0.0, TextKind::Other, true},
                                                                  {"", 0.0, TextKind::Other, true},
                                                              });
  auto ok_secondary = std::make_shared<SequenceBackend>(
      "secondary", std::vector<SequenceBackend::Spec>{
                       {"回退结果一", 0.9, TextKind::Chinese},
                       {"回退结果二", 0.9, TextKind::Chinese},
                   });
  PipelineStats fallback_stats;
  Document fb = OcrPipeline(config, {failing, ok_secondary}).process_image(make_lines(300, 140, 2),
                                                                          "", "", "", &fallback_stats);
  CHECK_EQ(fallback_stats.primary_failures, 2);
  CHECK_EQ(fallback_stats.cascade_calls, 2);
  REQUIRE(fb.pages[0].nodes.size() == static_cast<size_t>(2));
  CHECK_EQ(fb.pages[0].nodes[0].text, std::string("回退结果一"));
}

OCRPRO_TEST(pipeline_maps_coordinates_after_rotation) {
  auto primary = std::make_shared<SequenceBackend>(
      "m", std::vector<SequenceBackend::Spec>{
               {"第一行", 0.9, TextKind::Chinese},
               {"第二行", 0.9, TextKind::Chinese},
               {"第三行", 0.9, TextKind::Chinese},
           });
  PipelineConfig config;
  config.allow_classical_detector = true;
  config.preprocess.rotate_degrees = 180.0;
  OcrPipeline pipe(config, {primary, nullptr});
  const Image img = make_lines(360, 240, 3);
  const Page page = pipe.process_page(img, 0);

  CHECK_EQ(page.coordinates.processed_width, 360);
  CHECK_EQ(page.coordinates.processed_height, 240);
  REQUIRE(page.nodes.size() == static_cast<size_t>(3));

  // Processed -> original round trip through the stored affines.
  const Affine fwd = page.coordinates.original_to_processed;
  const Point orig = page.coordinates.processed_to_original.apply(Point{20, 30});
  const Point back = fwd.apply(orig);
  CHECK_NEAR(back.x, 20.0, 1e-6);
  CHECK_NEAR(back.y, 30.0, 1e-6);

  for (const auto& n : page.nodes) {
    CHECK(n.bbox.x >= 0 && n.bbox.y >= 0);
    CHECK(n.bbox.right() <= 360.0 + 1e-6);
    CHECK(n.bbox.bottom() <= 240.0 + 1e-6);
  }
  // After layout, nodes are ordered top-to-bottom in original coordinates.
  CHECK(page.nodes[0].bbox.y < page.nodes[1].bbox.y);
  // Detection ran on the 180° rotated image, so the last fixture text sits at the top.
  double y_first = -1.0, y_third = -1.0;
  for (const auto& n : page.nodes) {
    if (n.text == "第一行") y_first = n.bbox.y;
    if (n.text == "第三行") y_third = n.bbox.y;
  }
  CHECK(y_first > 0 && y_third > 0);
  CHECK(y_third < y_first);
}

OCRPRO_TEST(pipeline_tiling_produces_bounded_regions) {
  auto primary = std::make_shared<SequenceBackend>(
      "m", std::vector<SequenceBackend::Spec>(20, {"分块识别", 0.9, TextKind::Chinese}));
  PipelineConfig config;
  config.allow_classical_detector = true;
  config.enable_tiling = true;
  config.max_tile_side = 800;
  config.tile_overlap = 64;
  PipelineStats stats;
  OcrPipeline pipe(config, {primary, nullptr});
  const Image wide = make_lines(1800, 400, 3);
  const Page page = pipe.process_page(wide, 0, "", "", &stats);
  CHECK(stats.regions > 0);
  CHECK(!page.nodes.empty());
  for (const auto& n : page.nodes) {
    CHECK(n.bbox.x >= 0 && n.bbox.y >= 0);
    CHECK(n.bbox.right() <= 1801.0);
    CHECK(n.bbox.bottom() <= 401.0);
  }
}


OCRPRO_TEST(pipeline_refuses_silent_classical_detector_fallback) {
  auto primary = std::make_shared<SequenceBackend>("primary-v1", std::vector<SequenceBackend::Spec>{
      {"文本", 0.9, TextKind::Chinese},
  });
  PipelineConfig config;  // allow_classical_detector stays false
  bool threw = false;
  try {
    OcrPipeline pipe(config, {primary, nullptr});
  } catch (const std::invalid_argument&) {
    threw = true;
  }
  CHECK(threw);

  // Explicit opt-in still works and reports the detector actually used.
  config.allow_classical_detector = true;
  OcrPipeline pipe(config, {primary, nullptr});
  CHECK_EQ(pipe.detector_id(), std::string("classical-cc-v1"));
}

OCRPRO_TEST(language_router_classifies_scripts_without_altering_text) {
  using language::analyze_script;
  using language::route_text;
  const auto zh = route_text("牛顿运动定律");
  CHECK(zh.kind == TextKind::Chinese);
  CHECK_EQ(zh.language, std::string("zh"));
  CHECK(zh.confident);
  CHECK(!zh.multilingual);

  const auto en = route_text("Newton second law");
  CHECK(en.kind == TextKind::English);
  CHECK_EQ(en.language, std::string("en"));
  CHECK(en.confident);

  const auto mixed = route_text("今天学习 Newton's second law");
  CHECK(mixed.kind == TextKind::Mixed);
  CHECK_EQ(mixed.language, std::string("mixed"));
  CHECK(mixed.multilingual);

  const auto digits = route_text("12345");
  CHECK(digits.kind == TextKind::Number);
  CHECK(!digits.confident);

  const auto empty = route_text("   ");
  CHECK(empty.kind == TextKind::Other);
  CHECK_EQ(empty.language, std::string("unknown"));

  // A contradicting hint must never override the observed script.
  const auto hinted = route_text("牛顿运动定律", "en");
  CHECK(hinted.kind == TextKind::Chinese);
  CHECK(hinted.reason.find("ignored") != std::string::npos);

  const auto profile = analyze_script("定律 F = ma 123");
  CHECK(profile.cjk == 2);
  CHECK(profile.latin == 3);   // F, m, a
  CHECK(profile.digit == 3);
  CHECK(profile.punctuation == 1);  // '='
  CHECK(profile.total == 9);

  CHECK(language::texts_disagree("F = ma", "F=ma ") == false);  // spacing only
  CHECK(language::texts_disagree("F = ma", "F = mb"));
}

OCRPRO_TEST(pipeline_language_routing_lowers_confidence_on_disagreement) {
  auto primary = std::make_shared<SequenceBackend>("primary-v1", std::vector<SequenceBackend::Spec>{
      {"Newton second law", 0.90, TextKind::English},
      {"牛顿运动定律", 0.90, TextKind::Chinese},
  });
  auto en_model = std::make_shared<SequenceBackend>("en-handwriting", std::vector<SequenceBackend::Spec>{
      {"Newton second Iaw", 0.95, TextKind::English},  // disagrees with primary
      {"牛顿运动定律", 0.50, TextKind::Chinese},
  });
  PipelineConfig config;
  config.allow_classical_detector = true;
  ModelBinding binding{primary, nullptr, {{"en", en_model}}};
  PipelineStats stats;
  OcrPipeline pipe(config, binding);
  Document doc = pipe.process_image(make_lines(300, 140, 2), "routing", "", "", &stats);
  REQUIRE(doc.pages[0].nodes.size() == static_cast<size_t>(2));
  CHECK_EQ(stats.language_routed, 1);       // only the English region is routed
  CHECK_EQ(stats.language_disagreements, 1);
  // Disagreement keeps the original text of the winning model but lowers confidence.
  const auto& en_node = doc.pages[0].nodes[0];
  CHECK(en_node.confidence < 0.95);
  CHECK(en_node.confidence > 0.5);
  // Chinese region is not routed to the English model.
  CHECK_EQ(doc.pages[0].nodes[1].model_id, std::string("primary-v1"));
  CHECK(std::abs(doc.pages[0].nodes[1].confidence - 0.90) < 1e-9);
}

namespace {

/// Batch-capable test backend: returns one candidate per request, in order.
class BatchSequenceBackend : public IRecognitionEngine {
 public:
  BatchSequenceBackend(std::string id, std::vector<std::string> texts)
      : id_(std::move(id)), texts_(std::move(texts)) {}

  std::string id() const override { return id_; }
  std::string backend() const override { return "batch-test"; }
  bool available() const override { return true; }
  bool supports_batch() const override { return true; }

  RecognitionResponse recognize(const RecognitionRequest& req) const override {
    return make(req.region_index);
  }

  std::vector<RecognitionResponse> recognize_batch(
      const std::vector<RecognitionRequest>& requests) const override {
    ++batches;
    std::vector<RecognitionResponse> out;
    for (const auto& req : requests) out.push_back(make(req.region_index));
    return out;
  }

  static int batches;

 private:
  RecognitionResponse make(int index) const {
    RecognitionResponse resp;
    resp.model_id = id_;
    resp.backend = backend();
    if (index < 0 || index >= static_cast<int>(texts_.size())) {
      resp.error = "no text";
      return resp;
    }
    RecognitionCandidate c;
    c.text = texts_[static_cast<size_t>(index)];
    c.confidence = 0.9;
    c.kind = TextKind::Other;
    c.model_id = id_;
    resp.candidates.push_back(c);
    return resp;
  }

  std::string id_;
  std::vector<std::string> texts_;
};

int BatchSequenceBackend::batches = 0;

}  // namespace

OCRPRO_TEST(pipeline_batched_recognition_matches_single_calls) {
  std::vector<std::string> texts = {"第一行", "第二行", "第三行", "第四行"};
  auto batched = std::make_shared<BatchSequenceBackend>("batched", texts);
  auto single = std::make_shared<BatchSequenceBackend>("batched", texts);

  PipelineConfig config;
  config.allow_classical_detector = true;
  config.recognition_batch_size = 2;
  PipelineStats batched_stats;
  Document batched_doc =
      OcrPipeline(config, {batched, nullptr}).process_image(make_lines(360, 240, 4), "batch",
                                                            "", "", &batched_stats);

  config.recognition_batch_size = 1;
  PipelineStats single_stats;
  Document single_doc =
      OcrPipeline(config, {single, nullptr}).process_image(make_lines(360, 240, 4), "single",
                                                           "", "", &single_stats);

  REQUIRE(batched_doc.pages[0].nodes.size() == single_doc.pages[0].nodes.size());
  for (size_t i = 0; i < batched_doc.pages[0].nodes.size(); ++i) {
    CHECK_EQ(batched_doc.pages[0].nodes[i].text, single_doc.pages[0].nodes[i].text);
  }
  CHECK_EQ(batched_stats.primary_calls, single_stats.primary_calls);
  CHECK(BatchSequenceBackend::batches > 0);
}

namespace {

class BrokenDetector : public detection::ITextDetector {
 public:
  std::string id() const override { return "broken-detector"; }
  std::vector<detection::DetectedRegion> detect(const image::Image&,
                                                const detection::TextDetectorOptions&) const override {
    return {};
  }
  detection::DetectResult detect_checked(
      const image::Image&, const detection::TextDetectorOptions&) const override {
    detection::DetectResult result;
    result.error = "simulated provider failure";
    return result;
  }
};

class AlwaysFailingEngine : public IRecognitionEngine {
 public:
  std::string id() const override { return "failing"; }
  std::string backend() const override { return "test"; }
  bool available() const override { return true; }
  RecognitionResponse recognize(const RecognitionRequest&) const override {
    RecognitionResponse resp;
    resp.model_id = id();
    resp.error = "simulated recognition run failure";
    return resp;
  }
};

}  // namespace

OCRPRO_TEST(pipeline_propagates_detector_and_recognition_failures) {
  // A detector runtime failure must throw, never look like a blank page.
  PipelineConfig config;
  config.allow_classical_detector = true;
  auto detector = std::make_shared<BrokenDetector>();
  auto primary = std::make_shared<SequenceBackend>("primary", std::vector<SequenceBackend::Spec>{
      {"文本", 0.9, TextKind::Chinese}, {"文本", 0.9, TextKind::Chinese}});
  bool threw = false;
  try {
    OcrPipeline pipe(config, {primary, nullptr}, detector);
    pipe.process_image(make_lines(300, 140, 2), "t");
  } catch (const std::runtime_error& e) {
    threw = std::string(e.what()).find("text detection failed") != std::string::npos;
  }
  CHECK(threw);

  // Every region failing at runtime must also throw instead of emitting an empty page.
  auto failing = std::make_shared<AlwaysFailingEngine>();
  threw = false;
  try {
    OcrPipeline pipe(config, {failing, nullptr});
    pipe.process_image(make_lines(300, 140, 2), "t");
  } catch (const std::runtime_error& e) {
    threw = std::string(e.what()).find("text recognition failed") != std::string::npos;
  }
  CHECK(threw);
}

OCRPRO_TEST(pipeline_page_error_includes_region_stats_when_some_regions_succeed) {
  // A partially failing page still succeeds (failed regions are skipped and counted).
  auto partial = std::make_shared<SequenceBackend>(
      "partial", std::vector<SequenceBackend::Spec>{{"ok", 0.9, TextKind::English, false},
                                                    {"", 0.0, TextKind::Other, true}});
  PipelineConfig config;
  config.allow_classical_detector = true;
  PipelineStats stats;
  OcrPipeline pipe(config, {partial, nullptr});
  Document doc = pipe.process_image(make_lines(300, 140, 2), "t", "", "", &stats);
  CHECK_EQ(doc.pages[0].nodes.size(), static_cast<size_t>(1));
  CHECK_EQ(stats.primary_failures, 1);
}

OCRPRO_TEST(process_pages_parallel_matches_sequential_order) {
  const std::string base = ::ocrpro::test::temp_path("ocrpro_par_page");
  std::vector<std::string> paths;
  for (int i = 0; i < 3; ++i) {
    const std::string path = base + std::to_string(i) + ".png";
    image::save_png(path, make_lines(300, 140, 2));
    paths.push_back(path);
  }
  auto backend = std::make_shared<SequenceBackend>(
      "par", std::vector<SequenceBackend::Spec>{{"甲", 0.9, TextKind::Chinese},
                                                {"乙", 0.9, TextKind::Chinese}});
  PipelineConfig config;
  config.allow_classical_detector = true;
  OcrPipeline pipe(config, {backend, nullptr});

  std::vector<PipelineStats> stats_seq;
  const auto seq = process_pages(pipe, paths, 1, &stats_seq);
  std::vector<PipelineStats> stats_par;
  const auto par = process_pages(pipe, paths, 3, &stats_par);

  REQUIRE(seq.size() == par.size());
  REQUIRE(seq.size() == static_cast<size_t>(3));
  for (size_t i = 0; i < seq.size(); ++i) {
    CHECK_EQ(seq[i].index, static_cast<int>(i));
    CHECK_EQ(seq[i].nodes.size(), par[i].nodes.size());
    for (size_t k = 0; k < seq[i].nodes.size(); ++k) {
      CHECK_EQ(seq[i].nodes[k].text, par[i].nodes[k].text);
    }
    CHECK_EQ(stats_seq[i].regions, stats_par[i].regions);
  }
  for (const auto& path : paths) std::remove(path.c_str());
}

OCRPRO_TEST(oom_error_classifier_matches_provider_messages) {
  using core::is_out_of_memory_error;
  CHECK(is_out_of_memory_error("CUDA error: CUDA_ERROR_OUT_OF_MEMORY: out of memory"));
  CHECK(is_out_of_memory_error("std::bad_alloc"));
  CHECK(is_out_of_memory_error("Failed to allocate memory for tensor"));
  CHECK(is_out_of_memory_error("D3D12: Not enough memory"));
  CHECK(is_out_of_memory_error("E_OUTOFMEMORY"));
  // Unrelated runtime failures must not be treated as OOM (they are not retried smaller).
  CHECK(!is_out_of_memory_error(""));
  CHECK(!is_out_of_memory_error("Gelu node failed: invalid input shape"));
  CHECK(!is_out_of_memory_error("Unknown provider name"));
  CHECK(!is_out_of_memory_error("room not found"));
}
