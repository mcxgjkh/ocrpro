#include "confidence/calibration.hpp"

#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>

#include "test_framework.hpp"
#include "test_paths.hpp"

using namespace ocrpro;
using namespace ocrpro::confidence;
using namespace ocrpro::odm;

namespace {

TextNode make_node(std::string id, double conf, TextKind kind, const std::string& model) {
  TextNode n;
  n.id = std::move(id);
  n.original_text = "文本";
  n.text = n.original_text;
  n.confidence = conf;
  n.kind = kind;
  n.model_id = model;
  return n;
}

}  // namespace

OCRPRO_TEST(confidence_level_boundaries) {
  const Thresholds t;
  CHECK(level_for(0.95, t) == ConfidenceLevel::High);
  CHECK(level_for(0.90, t) == ConfidenceLevel::High);
  CHECK(level_for(0.899, t) == ConfidenceLevel::Medium);
  CHECK(level_for(0.75, t) == ConfidenceLevel::Medium);
  CHECK(level_for(0.74, t) == ConfidenceLevel::Low);
  CHECK(level_for(0.55, t) == ConfidenceLevel::Low);
  CHECK(level_for(0.549, t) == ConfidenceLevel::VeryLow);
  CHECK(is_review_level(ConfidenceLevel::Low));
  CHECK(is_review_level(ConfidenceLevel::VeryLow));
  CHECK(!is_review_level(ConfidenceLevel::High));
}

OCRPRO_TEST(confidence_apply_marks_review_without_touching_original_marks) {
  Document doc;
  Page p;
  p.index = 0;
  TextNode high = make_node("high", 0.97, TextKind::Chinese, "m1");
  TextNode low = make_node("low", 0.62, TextKind::Chinese, "m1");
  low.original_highlighter = true;
  TextNode verylow = make_node("verylow", 0.30, TextKind::English, "m2");
  TextNode confirmed = make_node("confirmed", 0.40, TextKind::Chinese, "m1");
  confirmed.confirmed = true;
  TextNode edited = make_node("edited", 0.40, TextKind::Mixed, "m1");
  edited.human_edited = true;
  edited.confirmed = true;
  p.nodes = {high, low, verylow, confirmed, edited};
  doc.pages.push_back(p);

  Calibrator identity("identity-v1");
  identity.apply(doc);

  CHECK(doc.pages[0].nodes[0].confidence_level == ConfidenceLevel::High);
  CHECK(!doc.pages[0].nodes[0].needs_review);
  CHECK(doc.pages[0].nodes[1].confidence_level == ConfidenceLevel::Low);
  CHECK(doc.pages[0].nodes[1].needs_review);
  CHECK(doc.pages[0].nodes[1].original_highlighter);  // preserved
  CHECK(doc.pages[0].nodes[2].confidence_level == ConfidenceLevel::VeryLow);
  CHECK(doc.pages[0].nodes[2].needs_review);
  CHECK(!doc.pages[0].nodes[3].needs_review);  // confirmed stays clear
  CHECK(!doc.pages[0].nodes[4].needs_review);
  CHECK(doc.pages[0].nodes[4].human_edited);
  CHECK(doc.confidence_info.calibrated);
  CHECK_EQ(doc.confidence_info.calibrator_id, std::string("identity-v1"));
  CHECK_EQ(doc.confidence_info.review_count, 2);

  // Review highlighting is a separate concept from an original highlighter mark.
  CHECK(should_highlight_for_review(doc.pages[0].nodes[1], true));
  CHECK(!should_highlight_for_review(doc.pages[0].nodes[1], false));
}

OCRPRO_TEST(confidence_fit_reduces_ece_on_overconfident_samples) {
  // Model is overconfident: raw 0.9 is only right 60% of the time, raw 0.6 only 20%.
  std::vector<CalibrationSample> samples;
  for (int i = 0; i < 100; ++i) samples.push_back({0.95, (i % 10) < 6});
  for (int i = 0; i < 100; ++i) samples.push_back({0.85, (i % 10) < 5});
  for (int i = 0; i < 100; ++i) samples.push_back({0.70, (i % 10) < 3});
  for (int i = 0; i < 100; ++i) samples.push_back({0.60, (i % 10) < 2});

  const CalibrationParams p = Calibrator::fit("ppocr-v5-ch", "zh", samples);
  CHECK_EQ(p.sample_count, 400);
  CHECK(p.a < 1.0);  // learned slope shrinks overconfidence
  CHECK(p.ece_after < p.ece_before);
  CHECK(p.ece_after < 0.05);
  CHECK(p.ece_before > 0.15);

  // Calibrated probabilities for raw 0.6 should be much lower than 0.6.
  CHECK(p.apply(0.6) < 0.3);
  CHECK(p.apply(0.0) >= 0.0);
  CHECK(p.apply(1.0) <= 1.0);
}

OCRPRO_TEST(confidence_fit_rejects_empty_samples) {
  bool threw = false;
  try {
    Calibrator::fit("m", "zh", {});
  } catch (const std::invalid_argument&) {
    threw = true;
  }
  CHECK(threw);
}

OCRPRO_TEST(calibrator_json_and_fallback_lookup) {
  Calibrator c("cal-v1");
  CalibrationParams specific{"m1", "zh", 0.8, -0.5, 100, 0.2, 0.03};
  CalibrationParams wildcard{"*", "*", 0.9, 0.1, 50, 0.1, 0.02};
  c.set_params(specific);
  c.set_params(wildcard);

  const std::string dump = c.to_json(2);
  Calibrator loaded = Calibrator::from_json(dump);
  CHECK_EQ(loaded.id(), std::string("cal-v1"));
  CHECK_NEAR(loaded.calibrate(0.9, "m1", "zh"), specific.apply(0.9), 1e-12);
  // Unknown model/kind falls back to *|*.
  CHECK_NEAR(loaded.calibrate(0.9, "unknown", "formula"), wildcard.apply(0.9), 1e-12);

  // A per-model "*" entry wins over "*|kind".
  Calibrator c2("cal-v2");
  c2.set_params(CalibrationParams{"m1", "*", 2.0, 0.0, 10, 0, 0});
  c2.set_params(CalibrationParams{"*", "zh", 0.5, 0.0, 10, 0, 0});
  const CalibrationParams model_wild{"m1", "*", 2.0, 0.0};
  const CalibrationParams kind_wild{"*", "zh", 0.5, 0.0};
  CHECK_NEAR(c2.calibrate(0.7, "m1", "zh"), model_wild.apply(0.7), 1e-12);
  CHECK_NEAR(c2.calibrate(0.7, "m2", "zh"), kind_wild.apply(0.7), 1e-12);
}

OCRPRO_TEST(ece_of_perfectly_calibrated_bins_is_small) {
  // Every sample has confidence exactly equal to its observed accuracy.
  std::vector<CalibrationSample> samples;
  for (int i = 0; i < 10; ++i) samples.push_back({0.8, true});
  for (int i = 0; i < 2; ++i) samples.push_back({0.8, false});
  const CalibrationParams identity{"m", "zh"};
  const double ece = expected_calibration_error(samples, identity);
  CHECK(ece < 0.12);  // bin edges are coarse (0.8 lands in bin 8 => 0.8 vs 0.833)
  CHECK(ece >= 0.0);
}

OCRPRO_TEST(committed_synthetic_calibration_loads_and_lowers_overconfidence) {
  std::ifstream in(::ocrpro::test::repo_path("ml/models/calibration/ppocrv6-small-synthetic-platt.json"));
  REQUIRE(in.good());
  std::stringstream ss;
  ss << in.rdbuf();
  const auto cal = Calibrator::from_json(ss.str());
  CHECK_EQ(cal.id(), std::string("ppocrv6-small-synthetic-platt"));
  const double before = 0.97;
  const double after = cal.calibrate(before, "ppocrv6-small-onnx", "zh");
  CHECK(after < before);
  CHECK(after > 0.0);
  // Unknown model falls back to identity because only model-specific params are stored.
  CHECK(std::abs(cal.calibrate(before, "other-model", "zh") - before) < 1e-9);
}

OCRPRO_TEST(calibrator_profile_thresholds_roundtrip) {
  const std::string profile = R"({
    "id": "p1",
    "thresholds": {"high": 0.52, "medium": 0.45, "low": 0.35},
    "params": [{"model_id": "m", "kind": "*", "a": 0.5, "b": -0.5, "sample_count": 10}]
  })";
  const auto cal = Calibrator::from_json(profile);
  CHECK(cal.has_thresholds());
  CHECK(std::abs(cal.thresholds().medium - 0.45) < 1e-9);
  CHECK(level_for(cal.calibrate(0.99, "m", "zh"), cal.thresholds()) != ConfidenceLevel::VeryLow);
  const auto reloaded = Calibrator::from_json(cal.to_json());
  CHECK(reloaded.has_thresholds());
  CHECK(std::abs(reloaded.thresholds().high - 0.52) < 1e-9);

  // Invalid threshold ordering is ignored (defaults used).
  const auto bad = Calibrator::from_json(R"({"id":"bad","thresholds":{"high":0.3,"medium":0.8,"low":0.5},"params":[]})");
  CHECK(!bad.has_thresholds());
  // Profiles without thresholds keep the previous behaviour.
  CHECK(!Calibrator::from_json(R"({"id":"x","params":[]})").has_thresholds());
}
