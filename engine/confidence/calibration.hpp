#pragma once

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/types.hpp"
#include "document/odm.hpp"

namespace ocrpro::confidence {

/// One (raw confidence -> probability correct) observation used for calibration.
struct CalibrationSample {
  double raw_confidence = 0.0;
  bool correct = false;
};

/// Per (model, text kind) Platt-scaling parameters:
///   calibrated = sigmoid(a * logit(raw) + b)
struct CalibrationParams {
  std::string model_id;
  std::string kind;  // "zh" | "en" | "mixed" | "formula" | ... | "*"
  double a = 1.0;
  double b = 0.0;
  int sample_count = 0;
  double ece_before = 0.0;
  double ece_after = 0.0;

  double apply(double raw) const;
};

/// Thresholds on **calibrated** confidence. They are configurable because different
/// products accept different amounts of review noise.
struct Thresholds {
  double high = 0.90;      // >= high       -> High (no highlight)
  double medium = 0.75;    // >= medium     -> Medium (no highlight)
  double low = 0.55;       // >= low        -> Low (yellow highlight)
                           // <  low        -> VeryLow (yellow + review queue)
};

ConfidenceLevel level_for(double calibrated, const Thresholds& thresholds = {});
bool is_review_level(ConfidenceLevel level);

/// Logistic calibration registry keyed by (model_id, kind) with wildcard fallback.
class Calibrator {
 public:
  explicit Calibrator(std::string id = "identity");

  const std::string& id() const { return id_; }

  /// Fit Platt parameters from samples. Throws std::invalid_argument on empty input.
  static CalibrationParams fit(const std::string& model_id, const std::string& kind,
                               const std::vector<CalibrationSample>& samples);

  void set_params(const CalibrationParams& params);
  /// Lookup order: model|kind -> model|* -> *|kind -> *|* -> identity (a=1,b=0).
  CalibrationParams params_for(std::string_view model_id, std::string_view kind) const;

  double calibrate(double raw, std::string_view model_id, std::string_view kind) const;

  /// Recompute calibrated confidence, level, needs_review and summary counters for
  /// every node. Human-confirmed nodes keep `needs_review = false`; existing
  /// `human_edited` / `original_highlighter` flags are never modified.
  void apply(odm::Document& doc, const Thresholds& thresholds = {}) const;

  /// Optional per-profile decision thresholds stored alongside fitted parameters.
  /// `apply()` only uses the thresholds passed to it; callers can read these when a
  /// calibration profile was tuned together with its decision boundaries.
  void set_thresholds(const Thresholds& thresholds) { thresholds_ = thresholds; }
  bool has_thresholds() const { return thresholds_.has_value(); }
  Thresholds thresholds() const { return thresholds_.value_or(Thresholds{}); }

  std::string to_json(int indent = 2) const;
  static Calibrator from_json(const std::string& json_text);

 private:
  std::string id_;
  std::map<std::string, CalibrationParams> params_;
  std::optional<Thresholds> thresholds_;

  static std::string key(std::string_view model, std::string_view kind);
};

/// Expected Calibration Error with `bins` equal-width bins.
double expected_calibration_error(const std::vector<CalibrationSample>& samples,
                                  const CalibrationParams& params, int bins = 10);

/// Decides whether a node should be drawn with the yellow "please review" background.
/// Original highlighter marks are a separate field and never mixed into this decision.
bool should_highlight_for_review(const odm::TextNode& node, bool include_review_highlights);

}  // namespace ocrpro::confidence
