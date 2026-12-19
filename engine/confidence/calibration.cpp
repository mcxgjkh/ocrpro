#include "confidence/calibration.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>

#include <nlohmann/json.hpp>

namespace ocrpro::confidence {

using json = nlohmann::json;

namespace {

double clamp_prob(double p) {
  constexpr double kEps = 1e-4;
  return std::min(1.0 - kEps, std::max(kEps, p));
}

double logit(double p) { return std::log(clamp_prob(p) / (1.0 - clamp_prob(p))); }

double sigmoid(double z) {
  if (z >= 0.0) {
    const double e = std::exp(-z);
    return 1.0 / (1.0 + e);
  }
  const double e = std::exp(z);
  return e / (1.0 + e);
}

}  // namespace

double CalibrationParams::apply(double raw) const {
  const double p = sigmoid(a * logit(raw) + b);
  return std::min(1.0, std::max(0.0, p));
}

ConfidenceLevel level_for(double calibrated, const Thresholds& t) {
  if (calibrated >= t.high) return ConfidenceLevel::High;
  if (calibrated >= t.medium) return ConfidenceLevel::Medium;
  if (calibrated >= t.low) return ConfidenceLevel::Low;
  return ConfidenceLevel::VeryLow;
}

bool is_review_level(ConfidenceLevel level) {
  return level == ConfidenceLevel::Low || level == ConfidenceLevel::VeryLow;
}

Calibrator::Calibrator(std::string id) : id_(std::move(id)) {}

std::string Calibrator::key(std::string_view model, std::string_view kind) {
  return std::string(model) + "|" + std::string(kind);
}

CalibrationParams Calibrator::fit(const std::string& model_id, const std::string& kind,
                                  const std::vector<CalibrationSample>& samples) {
  if (samples.empty()) {
    throw std::invalid_argument("cannot fit calibrator with zero samples");
  }
  CalibrationParams params;
  params.model_id = model_id;
  params.kind = kind;
  params.sample_count = static_cast<int>(samples.size());

  const double positives =
      static_cast<double>(std::count_if(samples.begin(), samples.end(),
                                        [](const CalibrationSample& s) { return s.correct; }));
  const double base_rate = (positives + 0.5) / (static_cast<double>(samples.size()) + 1.0);
  // Start from the base-rate intercept: with a = 1 this avoids overconfident starts.
  double a = 1.0;
  double b = std::log(base_rate / (1.0 - base_rate));

  const double lr = 0.2;
  const double l2 = 1e-3;
  const int iterations = 600;
  for (int it = 0; it < iterations; ++it) {
    double grad_a = 0.0;
    double grad_b = 0.0;
    for (const auto& s : samples) {
      const double z = logit(s.raw_confidence);
      const double pred = sigmoid(a * z + b);
      const double err = pred - (s.correct ? 1.0 : 0.0);
      grad_a += err * z;
      grad_b += err;
    }
    const double n = static_cast<double>(samples.size());
    grad_a = grad_a / n + l2 * (a - 1.0);  // light shrinkage towards identity slope
    grad_b = grad_b / n;
    a -= lr * grad_a;
    b -= lr * grad_b;
  }

  // Keep the calibration monotonic and numerically safe.
  params.a = std::min(8.0, std::max(0.05, a));
  params.b = std::min(12.0, std::max(-12.0, b));
  params.ece_before = expected_calibration_error(
      samples, CalibrationParams{model_id, kind, 1.0, 0.0, params.sample_count, 0.0, 0.0});
  params.ece_after = expected_calibration_error(samples, params);
  return params;
}

void Calibrator::set_params(const CalibrationParams& params) {
  params_[key(params.model_id, params.kind)] = params;
}

CalibrationParams Calibrator::params_for(std::string_view model_id, std::string_view kind) const {
  const std::string k1 = key(model_id, kind);
  auto it = params_.find(k1);
  if (it != params_.end()) return it->second;
  it = params_.find(key(model_id, "*"));
  if (it != params_.end()) return it->second;
  it = params_.find(key("*", kind));
  if (it != params_.end()) return it->second;
  it = params_.find(key("*", "*"));
  if (it != params_.end()) return it->second;
  return CalibrationParams{std::string(model_id), std::string(kind)};
}

double Calibrator::calibrate(double raw, std::string_view model_id, std::string_view kind) const {
  if (!std::isfinite(raw)) return 0.0;
  return params_for(model_id, kind).apply(std::min(1.0, std::max(0.0, raw)));
}

void Calibrator::apply(odm::Document& doc, const Thresholds& thresholds) const {
  for (auto* node : doc.all_nodes()) {
    const double calibrated =
        calibrate(node->confidence, node->model_id, std::string(to_string(node->kind)));
    node->calibrated_confidence = calibrated;
    node->confidence_level = level_for(calibrated, thresholds);
    node->needs_review = !node->confirmed && is_review_level(node->confidence_level);
  }
  doc.confidence_info.calibrated = true;
  doc.confidence_info.calibrator_id = id_;
  doc.refresh_confidence_info();
}

std::string Calibrator::to_json(int indent) const {
  json j;
  j["id"] = id_;
  json params = json::array();
  for (const auto& [k, p] : params_) {
    params.push_back({{"model_id", p.model_id},       {"kind", p.kind},
                      {"a", p.a},                     {"b", p.b},
                      {"sample_count", p.sample_count},
                      {"ece_before", p.ece_before},   {"ece_after", p.ece_after}});
  }
  j["params"] = params;
  if (thresholds_.has_value()) {
    j["thresholds"] = {{"high", thresholds_->high},
                       {"medium", thresholds_->medium},
                       {"low", thresholds_->low}};
  }
  return j.dump(indent);
}

Calibrator Calibrator::from_json(const std::string& json_text) {
  json j;
  try {
    j = json::parse(json_text);
  } catch (const std::exception& e) {
    throw std::runtime_error(std::string("calibrator JSON parse error: ") + e.what());
  }
  Calibrator c(j.value("id", "identity"));
  if (j.contains("params") && j["params"].is_array()) {
    for (const auto& pj : j["params"]) {
      CalibrationParams p;
      p.model_id = pj.value("model_id", "*");
      p.kind = pj.value("kind", "*");
      p.a = pj.value("a", 1.0);
      p.b = pj.value("b", 0.0);
      p.sample_count = pj.value("sample_count", 0);
      p.ece_before = pj.value("ece_before", 0.0);
      p.ece_after = pj.value("ece_after", 0.0);
      c.set_params(p);
    }
  }
  if (j.contains("thresholds") && j["thresholds"].is_object()) {
    const auto& tj = j["thresholds"];
    Thresholds t;
    t.high = tj.value("high", t.high);
    t.medium = tj.value("medium", t.medium);
    t.low = tj.value("low", t.low);
    if (t.low > 0.0 && t.low <= t.medium && t.medium <= t.high && t.high <= 1.0) {
      c.set_thresholds(t);
    }
  }
  return c;
}

double expected_calibration_error(const std::vector<CalibrationSample>& samples,
                                  const CalibrationParams& params, int bins) {
  if (samples.empty() || bins <= 0) return 0.0;
  std::vector<double> conf_sum(static_cast<size_t>(bins), 0.0);
  std::vector<double> acc_sum(static_cast<size_t>(bins), 0.0);
  std::vector<int> counts(static_cast<size_t>(bins), 0);
  for (const auto& s : samples) {
    const double p = params.apply(s.raw_confidence);
    int bin = static_cast<int>(p * bins);
    bin = std::min(bins - 1, std::max(0, bin));
    conf_sum[static_cast<size_t>(bin)] += p;
    acc_sum[static_cast<size_t>(bin)] += s.correct ? 1.0 : 0.0;
    counts[static_cast<size_t>(bin)] += 1;
  }
  double ece = 0.0;
  const double n = static_cast<double>(samples.size());
  for (int i = 0; i < bins; ++i) {
    if (counts[static_cast<size_t>(i)] == 0) continue;
    const double avg_conf = conf_sum[static_cast<size_t>(i)] / counts[static_cast<size_t>(i)];
    const double avg_acc = acc_sum[static_cast<size_t>(i)] / counts[static_cast<size_t>(i)];
    ece += (counts[static_cast<size_t>(i)] / n) * std::abs(avg_conf - avg_acc);
  }
  return ece;
}

bool should_highlight_for_review(const odm::TextNode& node, bool include_review_highlights) {
  if (!include_review_highlights) return false;
  return node.needs_review && !node.confirmed;
}

}  // namespace ocrpro::confidence
