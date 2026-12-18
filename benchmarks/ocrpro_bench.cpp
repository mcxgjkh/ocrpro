// OCR Pro engine benchmark: measures preprocessing + classical detection throughput
// and detection recall on the synthetic baseline dataset. No ML recognition model is
// bundled, so recognition latency is NOT measured here (reported honestly as null).

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <numeric>
#include <string>
#include <thread>
#include <vector>

#include <nlohmann/json.hpp>

#include "detection/detector.hpp"
#include "image/image.hpp"
#include "image/preprocess.hpp"

using namespace ocrpro;
using json = nlohmann::json;
using Clock = std::chrono::steady_clock;

namespace {

double iou(const Rect& a, const Rect& b) { return a.iou(b); }

double recall(const std::vector<Rect>& refs, const std::vector<Rect>& hyps, double threshold = 0.5) {
  if (refs.empty()) return 1.0;
  std::vector<bool> used(hyps.size(), false);
  int matched = 0;
  for (const auto& r : refs) {
    int best = -1;
    double best_iou = 0.0;
    for (size_t i = 0; i < hyps.size(); ++i) {
      if (used[i]) continue;
      const double v = iou(r, hyps[i]);
      if (v > best_iou) {
        best_iou = v;
        best = static_cast<int>(i);
      }
    }
    if (best >= 0 && best_iou >= threshold) {
      used[static_cast<size_t>(best)] = true;
      ++matched;
    }
  }
  return static_cast<double>(matched) / static_cast<double>(refs.size());
}

std::string read_file(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) throw std::runtime_error("cannot read " + path);
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

double memory_peak_mb() {
#if defined(__linux__)
  std::ifstream status("/proc/self/status");
  std::string line;
  while (std::getline(status, line)) {
    if (line.rfind("VmHWM:", 0) == 0) {
      long kb = 0;
      std::sscanf(line.c_str(), "VmHWM: %ld kB", &kb);
      return static_cast<double>(kb) / 1024.0;
    }
  }
#endif
  return -1.0;
}

}  // namespace

int main(int argc, char** argv) {
  std::string testdata = "testdata";
  std::string out_path;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--testdata" && i + 1 < argc) testdata = argv[++i];
    else if (arg == "--out" && i + 1 < argc) out_path = argv[++i];
  }
  try {
    const json manifest = json::parse(read_file(testdata + "/manifest.json"));
    detection::ClassicalTextDetector detector;
    image::PreprocessOptions preprocess_opts;  // grayscale default, no destructive ops
    detection::TextDetectorOptions detector_opts;

    json samples = json::array();
    std::map<std::string, std::vector<double>> scenario_recalls;
    std::map<std::string, std::vector<double>> scenario_ms;
    double total_pre_ms = 0.0, total_det_ms = 0.0;

    for (const auto& s : manifest["samples"]) {
      const std::string image_path = testdata + "/" + s["image"].get<std::string>();
      const std::string ref_path = testdata + "/" + s["reference"].get<std::string>();
      const image::Image img = image::load(image_path);
      const json ref = json::parse(read_file(ref_path));
      std::vector<Rect> ref_boxes;
      for (const auto& b : ref["boxes"]) {
        ref_boxes.push_back({b.value("x", 0.0), b.value("y", 0.0), b.value("w", 0.0), b.value("h", 0.0)});
      }

      const auto t0 = Clock::now();
      const auto pre = image::preprocess(img, preprocess_opts);
      const auto t1 = Clock::now();
      const auto regions = detector.detect(pre.image, detector_opts);
      const auto t2 = Clock::now();
      const double pre_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
      const double det_ms = std::chrono::duration<double, std::milli>(t2 - t1).count();
      total_pre_ms += pre_ms;
      total_det_ms += det_ms;

      std::vector<Rect> hyp;
      for (const auto& r : regions) hyp.push_back(r.rect);
      const double rec = recall(ref_boxes, hyp);
      const std::string scenario = s["scenario"].get<std::string>();
      scenario_recalls[scenario].push_back(rec);
      scenario_ms[scenario].push_back(pre_ms + det_ms);

      samples.push_back({{"id", s["id"]},
                         {"scenario", scenario},
                         {"preprocess_ms", pre_ms},
                         {"detect_ms", det_ms},
                         {"regions", regions.size()},
                         {"reference_regions", ref_boxes.size()},
                         {"detection_recall", rec}});
    }

    auto mean = [](const std::vector<double>& v) {
      return v.empty() ? 0.0 : std::accumulate(v.begin(), v.end(), 0.0) / v.size();
    };
    json scenarios = json::object();
    for (const auto& [name, values] : scenario_recalls) {
      scenarios[name] = {{"samples", values.size()},
                         {"mean_detection_recall", mean(values)},
                         {"mean_ms_per_page", mean(scenario_ms[name])}};
    }
    const double total_ms = total_pre_ms + total_det_ms;
    json report = {
        {"benchmark", "preprocess+detection"},
        {"recognition_backend", nullptr},
        {"note", "No ML recognition model bundled; recognition latency not measured. "
                 "Dataset is synthetic-baseline-v1 (rendered fonts), not real handwriting."},
        {"hardware", {{"os", "linux"}, {"cpu_count", std::thread::hardware_concurrency()}}},
        {"samples", samples},
        {"summary",
         {{"pages", samples.size()},
          {"total_preprocess_ms", total_pre_ms},
          {"total_detect_ms", total_det_ms},
          {"mean_ms_per_page", samples.empty() ? 0.0 : total_ms / samples.size()},
          {"peak_memory_mb", memory_peak_mb()}}},
        {"scenarios", scenarios}};

    const std::string dump = report.dump(2);
    if (!out_path.empty()) {
      std::ofstream out(out_path);
      out << dump << "\n";
      std::cout << "wrote " << out_path << "\n";
    } else {
      std::cout << dump << "\n";
    }
  } catch (const std::exception& e) {
    std::cerr << "benchmark failed: " << e.what() << "\n";
    return 1;
  }
  return 0;
}
